#include "a9_imu.hpp"
#include "../../picker_car_sensor_node.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>

using namespace std::chrono_literals;

A9Imu::A9Imu(PickerCarSensorNode * pickerCarSensorNode)
: CPUart(PConfig::get_pconfig()->car_imu_serial_name.c_str(),
         PConfig::get_pconfig()->car_imu_serial_baud_rate),
  pickerCarSensorNode_(pickerCarSensorNode)
{
    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][A9-IMU] 尝试打开串口 %s, 波特率 %d",
    //             PConfig::get_pconfig()->car_imu_serial_name.c_str(),
    //             PConfig::get_pconfig()->car_imu_serial_baud_rate);

    if (!this->is_ready())
    {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "[Sensor][A9-IMU] A9 IMU模块初始化失败 串口无法打开");
        return;
    }

    // IMU publisher
    picker_car_imu_publisher_ =
        pickerCarSensorNode_->create_publisher<sensor_msgs::msg::Imu>("/picker_car/imu", 10);

    // yaw_offset 参数
    pickerCarSensorNode_->declare_parameter<double>("imu_yaw_offset", 0.0);
    pickerCarSensorNode_->get_parameter("imu_yaw_offset", yaw_offset_);
    has_yaw_offset_ = true;

    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(),"[Sensor][A9-IMU] 开始初始化A9 IMU模块...");
    // RCLCPP_INFO(pickerCarSensorNode_->get_logger(),"[Sensor][A9-IMU] 读取配置 偏航角偏移 = %.2f °", yaw_offset_);

    // yaw 清零服务
    imu_zero_srv_ =
        pickerCarSensorNode_->create_service<std_srvs::srv::Trigger>(
            "/picker_car/imu_zero_yaw",
            std::bind(&A9Imu::zeroYawCallback, this,
                      std::placeholders::_1, std::placeholders::_2));

    running_.store(true);
    imu_thread_ = std::thread(&A9Imu::publish_imu_thread, this);
}

A9Imu::~A9Imu()
{
    running_.store(false);

    if (imu_thread_.joinable()) {
        imu_thread_.join();
    }

    if (pickerCarSensorNode_) {
        RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "[Sensor][A9-IMU] A9 IMU模块已安全关闭");
    }
}

void A9Imu::zeroYawCallback(
    const std::shared_ptr<std_srvs::srv::Trigger::Request>,
    std::shared_ptr<std_srvs::srv::Trigger::Response> res)
{
    {
        std::lock_guard<std::mutex> lk(data_mtx_);
        yaw_offset_ = angle_degree_[2];   // 当前原始地磁 yaw
        has_yaw_offset_ = true;
    }

    pickerCarSensorNode_->set_parameter(rclcpp::Parameter("imu_yaw_offset", yaw_offset_));

    res->success = true;
    res->message = "A9 IMU yaw zeroed";

    RCLCPP_INFO(pickerCarSensorNode_->get_logger(),"[Sensor][A9-IMU] 矫正IMU成功, 偏移 = %.2f ° 请记录...", yaw_offset_);
}

// CRC16-MODBUS
uint16_t A9Imu::crc16_modbus(const uint8_t* data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int j = 0; j < 8; ++j) {
            if (crc & 1) { crc >>= 1; crc ^= 0xA001; }
            else { crc >>= 1; }
        }
    }
    return crc;
}

std::vector<float> A9Imu::parse_floats_little_endian(const std::vector<uint8_t>& bytes)
{
    std::vector<float> out;
    if (bytes.size() % 4) return out;
    out.reserve(bytes.size() / 4);

    for (size_t i = 0; i < bytes.size(); i += 4) {
        uint32_t u = (uint32_t(bytes[i])      ) |
                     (uint32_t(bytes[i+1]) << 8) |
                     (uint32_t(bytes[i+2]) << 16) |
                     (uint32_t(bytes[i+3]) << 24);
        float f;
        std::memcpy(&f, &u, sizeof(float));
        out.push_back(f);
    }
    return out;
}

void A9Imu::process_frame_0x2c(const std::vector<uint8_t>& frame_data)
{
    if (frame_data.size() < 49) return;

    uint16_t crc_calc  = crc16_modbus(&frame_data[2], 45);
    uint16_t crc_frame = uint16_t(frame_data[47]) | (uint16_t(frame_data[48]) << 8);
    if (crc_calc != crc_frame) {
        RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "[Sensor][A9-IMU] 0x2c帧CRC校验失败");
        return;
    }

    uint32_t ts_us = (uint32_t(frame_data[10]) << 24) |
                     (uint32_t(frame_data[9]) << 16) |
                     (uint32_t(frame_data[8]) << 8) |
                      uint32_t(frame_data[7]);

    std::vector<uint8_t> fbytes(frame_data.begin() + 7, frame_data.begin() + 47);
    auto floats = parse_floats_little_endian(fbytes);

    std::lock_guard<std::mutex> lk(data_mtx_);
    timestamp_ = double(ts_us) / 1e6;

    if (floats.size() >= 10) {
        angular_velocity_[0] = floats[1];
        angular_velocity_[1] = floats[2];
        angular_velocity_[2] = floats[3];

        acceleration_[0] = floats[4];
        acceleration_[1] = floats[5];
        acceleration_[2] = floats[6];

        magnetometer_[0] = floats[7];
        magnetometer_[1] = floats[8];
        magnetometer_[2] = floats[9];
    }

    pub_flag_[0] = false;
}

void A9Imu::process_frame_0x14(const std::vector<uint8_t>& frame_data)
{
    if (frame_data.size() < 25) return;

    uint16_t crc_calc  = crc16_modbus(&frame_data[2], 21);
    uint16_t crc_frame = uint16_t(frame_data[23]) | (uint16_t(frame_data[24]) << 8);
    if (crc_calc != crc_frame) {
        RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "[Sensor][A9-IMU] 0x14帧CRC校验失败");
        return;
    }

    std::vector<uint8_t> fbytes(frame_data.begin() + 7, frame_data.begin() + 23);
    auto floats = parse_floats_little_endian(fbytes);

    std::lock_guard<std::mutex> lk(data_mtx_);
    if (floats.size() >= 4) {
        angle_degree_[0] = floats[1];
        angle_degree_[1] = floats[2];
        angle_degree_[2] = floats[3];
    }

    pub_flag_[1] = false;
}

void A9Imu::flush_and_publish()
{
    if (pub_flag_[0] || pub_flag_[1]) return;
    pub_flag_[0] = pub_flag_[1] = true;
}

int A9Imu::read_a9_imu()
{
    bool expected = false;
    if (!is_busy_.compare_exchange_strong(expected, true)) {
        return 0;
    }

    unsigned char read_buffer[256];
    int result = 0;

    int read_len = this->read(read_buffer, sizeof(read_buffer));
    if (read_len > 0) {
        for (int i = 0; i < read_len; ++i) {
            uint8_t byte = read_buffer[i];

            if (frame_key_ == 0) {
                if (byte != 0xAA) { buffer_.clear(); frame_key_ = 0; continue; }
                buffer_.push_back(byte); frame_key_ = 1; continue;
            }

            if (frame_key_ == 1) {
                if (byte != 0x55) { buffer_.clear(); frame_key_ = 0; continue; }
                buffer_.push_back(byte); frame_key_ = 2; continue;
            }

            buffer_.push_back(byte);
            frame_key_++;

            if (frame_key_ < 3) continue;

            uint8_t len = buffer_[2];
            if (frame_key_ < int(len) + 5) continue;

            if (len == 0x2c && pub_flag_[0]) {
                process_frame_0x2c(buffer_);
            } else if (len == 0x14 && pub_flag_[1]) {
                process_frame_0x14(buffer_);
            } else {
                RCLCPP_WARN(pickerCarSensorNode_->get_logger(),
                           "[Sensor][A9-IMU] 不支持的帧长度: 0x%02x", len);
                buffer_.clear();
                frame_key_ = 0;
                continue;
            }

            if (!pub_flag_[0] && !pub_flag_[1]) {
                result = 1;
                flush_and_publish();
            }

            buffer_.clear();
            frame_key_ = 0;
        }
    }

    is_busy_.store(false);
    return result;
}

void A9Imu::publish_imu_thread()
{
    rclcpp::Rate rate(100);

    while (rclcpp::ok() && running_.load())
    {
        if (this->read_a9_imu())
        {
            float av[3], acc[3], ang_deg[3];
            double yaw_offset;
            bool has_off;

            {
                std::lock_guard<std::mutex> lk(data_mtx_);
                std::memcpy(av, angular_velocity_, sizeof(av));
                std::memcpy(acc, acceleration_, sizeof(acc));
                std::memcpy(ang_deg, angle_degree_, sizeof(ang_deg));
                yaw_offset = yaw_offset_;
                has_off = has_yaw_offset_;
            }

            sensor_msgs::msg::Imu imu;
            imu.header.stamp = pickerCarSensorNode_->now();
            imu.header.frame_id = "imu_link";

            double yaw_corrected = -ang_deg[2];
            if (has_off) yaw_corrected -= yaw_offset;

            if (yaw_corrected > 180.0) yaw_corrected -= 360.0;
            if (yaw_corrected < -180.0) yaw_corrected += 360.0;

            double angle_radian[3];
            angle_radian[0] = ang_deg[0] * M_PI / 180.0;
            angle_radian[1] = ang_deg[1] * M_PI / 180.0;
            angle_radian[2] = -yaw_corrected * M_PI / 180.0;

            tf2::Quaternion q;
            q.setRPY(angle_radian[0], -angle_radian[1], -angle_radian[2]);

            imu.orientation.x = q.x();
            imu.orientation.y = q.y();
            imu.orientation.z = q.z();
            imu.orientation.w = q.w();

            imu.orientation_covariance[0] = 1e6;
            imu.orientation_covariance[4] = 1e6;
            imu.orientation_covariance[8] = 1e-6;

            double acc_k = std::sqrt(acc[0]*acc[0] + acc[1]*acc[1] + acc[2]*acc[2]);
            if (acc_k == 0.0) acc_k = 1.0;

            imu.linear_acceleration.x = acc[0] * 9.8 / acc_k;
            imu.linear_acceleration.y = acc[1] * 9.8 / acc_k;
            imu.linear_acceleration.z = acc[2] * 9.8 / acc_k;

            imu.angular_velocity.x = av[0];
            imu.angular_velocity.y = av[1];
            imu.angular_velocity.z = av[2];

            picker_car_imu_publisher_->publish(imu);
        }

        rate.sleep();
    }
}

void A9Imu::print()
{
    std::lock_guard<std::mutex> lk(data_mtx_);

    printf("------------ A9 IMU 信息 -------------\n");
    printf("时间戳: %.6f s\n", timestamp_);
    printf("翻滚角X: %.2f °\n", angle_degree_[0]);
    printf("俯仰角Y: %.2f °\n", angle_degree_[1]);
    printf("偏航角Z: %.2f °\n", angle_degree_[2]);
    printf("角速度X: %.4f rad/s\n", angular_velocity_[0]);
    printf("角速度Y: %.4f rad/s\n", angular_velocity_[1]);
    printf("角速度Z: %.4f rad/s\n", angular_velocity_[2]);
    printf("加速度X: %.4f m/s^2\n", acceleration_[0] * 9.8);
    printf("加速度Y: %.4f m/s^2\n", acceleration_[1] * 9.8);
    printf("加速度Z: %.4f m/s^2\n", acceleration_[2] * 9.8);
    printf("磁力计X: %.2f\n", magnetometer_[0]);
    printf("磁力计Y: %.2f\n", magnetometer_[1]);
    printf("磁力计Z: %.2f\n", magnetometer_[2]);
    printf("-------------------------------------\n");
}
