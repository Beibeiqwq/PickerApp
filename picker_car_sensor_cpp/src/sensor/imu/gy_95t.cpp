#include "gy_95t.hpp"

#include "../../picker_car_sensor_node.hpp"
#include "../../../../common/config/pconfig.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

namespace
{
constexpr std::array<uint8_t, 4> kFrameHeader{0xA4, 0x03, 0x08, 0x23};
constexpr std::size_t kFrameSize = 40;
constexpr double kGravity = 9.80665;

int16_t readInt16(const std::array<uint8_t, kFrameSize> &frame, std::size_t low_index)
{
    const auto value = static_cast<uint16_t>(frame[low_index]) |
        (static_cast<uint16_t>(frame[low_index + 1]) << 8U);
    return static_cast<int16_t>(value);
}
}  // namespace

GY95t::GY95t(PickerCarSensorNode * pickerCarSensorNode)
: CPUart(PConfig::get_pconfig()->car_imu_serial_name.c_str(),
         PConfig::get_pconfig()->car_imu_serial_baud_rate),
  pickerCarSensorNode_(pickerCarSensorNode)
{
    const auto pconfig = PConfig::get_pconfig();
    time_offset_sec_ = pconfig->car_imu_time_offset_ms / 1000.0;
    gyro_z_bias_rad_s_ = pconfig->car_imu_gyro_z_bias_rad_s;
    gyro_z_scale_ = pconfig->car_imu_gyro_z_scale;
    roll_pitch_variance_ = std::max(0.0, pconfig->car_imu_roll_pitch_variance);
    yaw_variance_ = std::max(0.0, pconfig->car_imu_yaw_variance);
    gyro_xy_variance_ = std::max(0.0, pconfig->car_imu_gyro_xy_variance);
    gyro_z_variance_ = std::max(0.0, pconfig->car_imu_gyro_z_variance);
    accel_variance_ = std::max(0.0, pconfig->car_imu_accel_variance);

    picker_car_imu_publisher_ =
        pickerCarSensorNode_->create_publisher<sensor_msgs::msg::Imu>(
            "/picker_car/imu", 10);

    if (!this->is_ready())
    {
        RCLCPP_ERROR(
            pickerCarSensorNode_->get_logger(),
            "[Sensor][GY95T] IMU模块初始化失败，串口无法打开");
        return;
    }

    RCLCPP_INFO(
        pickerCarSensorNode_->get_logger(),
        "[Sensor][GY95T] 初始化完成，时间补偿 %.3f ms",
        time_offset_sec_ * 1000.0);

    running_ = true;
    publish_thread_ = std::thread(&GY95t::publish_imu_thread, this);
}

GY95t::~GY95t()
{
    running_ = false;
    if (publish_thread_.joinable())
    {
        publish_thread_.join();
    }
}

void GY95t::publish_imu_thread()
{
    while (running_ && rclcpp::ok())
    {
        if (!this->read_gy95t())
        {
            continue;
        }

        float acc_x;
        float acc_y;
        float acc_z;
        float gyro_x;
        float gyro_y;
        float gyro_z;
        float roll_value;
        float pitch_value;
        float yaw_value;
        rclcpp::Time stamp(0, 0, RCL_ROS_TIME);
        {
            std::lock_guard<std::mutex> lock(data_mutex_);
            acc_x = ACC_X;
            acc_y = ACC_Y;
            acc_z = ACC_Z;
            gyro_x = GYRO_X;
            gyro_y = GYRO_Y;
            gyro_z = GYRO_Z;
            roll_value = roll;
            pitch_value = pitch;
            yaw_value = yaw;
            stamp = sample_stamp_;
        }

        yaw_value = std::remainder(yaw_value, 360.0F);

        sensor_msgs::msg::Imu imu;
        imu.header.stamp = stamp;
        imu.header.frame_id = "imu_link";

        tf2::Quaternion orientation;
        orientation.setRPY(
            roll_value * M_PI / 180.0,
            pitch_value * M_PI / 180.0,
            yaw_value * M_PI / 180.0);
        orientation.normalize();
        imu.orientation = tf2::toMsg(orientation);

        imu.orientation_covariance[0] = roll_pitch_variance_;
        imu.orientation_covariance[4] = roll_pitch_variance_;
        imu.orientation_covariance[8] = yaw_variance_;

        imu.linear_acceleration.x = acc_x * kGravity;
        imu.linear_acceleration.y = acc_y * kGravity;
        imu.linear_acceleration.z = acc_z * kGravity;
        imu.linear_acceleration_covariance[0] = accel_variance_;
        imu.linear_acceleration_covariance[4] = accel_variance_;
        imu.linear_acceleration_covariance[8] = accel_variance_;

        imu.angular_velocity.x = gyro_x * M_PI / 180.0;
        imu.angular_velocity.y = gyro_y * M_PI / 180.0;
        imu.angular_velocity.z =
            (gyro_z * M_PI / 180.0 - gyro_z_bias_rad_s_) * gyro_z_scale_;
        imu.angular_velocity_covariance[0] = gyro_xy_variance_;
        imu.angular_velocity_covariance[4] = gyro_xy_variance_;
        imu.angular_velocity_covariance[8] = gyro_z_variance_;

        picker_car_imu_publisher_->publish(imu);
    }
}

bool GY95t::extractFrame(std::array<uint8_t, kFrameSize> &frame)
{
    while (receive_buffer_.size() >= kFrameHeader.size())
    {
        const auto header = std::search(
            receive_buffer_.begin(), receive_buffer_.end(),
            kFrameHeader.begin(), kFrameHeader.end());

        if (header == receive_buffer_.end())
        {
            if (receive_buffer_.size() > kFrameHeader.size() - 1)
            {
                receive_buffer_.erase(
                    receive_buffer_.begin(),
                    receive_buffer_.end() - (kFrameHeader.size() - 1));
            }
            return false;
        }

        receive_buffer_.erase(receive_buffer_.begin(), header);
        if (receive_buffer_.size() < kFrameSize)
        {
            return false;
        }

        uint8_t checksum = 0;
        for (std::size_t i = 0; i < kFrameSize - 1; ++i)
        {
            checksum = static_cast<uint8_t>(checksum + receive_buffer_[i]);
        }

        if (checksum != receive_buffer_[kFrameSize - 1])
        {
            receive_buffer_.erase(receive_buffer_.begin());
            continue;
        }

        std::copy_n(receive_buffer_.begin(), kFrameSize, frame.begin());
        receive_buffer_.erase(receive_buffer_.begin(), receive_buffer_.begin() + kFrameSize);
        return true;
    }

    return false;
}

bool GY95t::parseFrame(
    const std::array<uint8_t, kFrameSize> &frame,
    const rclcpp::Time &stamp)
{
    const float acc_x = readInt16(frame, 4) * 16.0F / 32768.0F;
    const float acc_y = readInt16(frame, 6) * 16.0F / 32768.0F;
    const float acc_z = readInt16(frame, 8) * 16.0F / 32768.0F;
    const float gyro_x = readInt16(frame, 10) * 2000.0F / 32768.0F;
    const float gyro_y = readInt16(frame, 12) * 2000.0F / 32768.0F;
    const float gyro_z = readInt16(frame, 14) * 2000.0F / 32768.0F;

    std::lock_guard<std::mutex> lock(data_mutex_);
    ACC_X = acc_x;
    ACC_Y = acc_y;
    ACC_Z = acc_z;
    GYRO_X = gyro_x;
    GYRO_Y = gyro_y;
    GYRO_Z = gyro_z;
    roll = 0.01F * readInt16(frame, 16);
    pitch = 0.01F * readInt16(frame, 18);
    yaw = 0.01F * readInt16(frame, 20);
    leve = frame[22];
    temperature = 0.01F * static_cast<float>(
        static_cast<uint16_t>(frame[23]) | (static_cast<uint16_t>(frame[24]) << 8U));
    MAG_X = readInt16(frame, 25);
    MAG_Y = readInt16(frame, 27);
    MAG_Z = readInt16(frame, 29);
    Q_x = readInt16(frame, 31) / 10000.0F;
    Q_y = readInt16(frame, 33) / 10000.0F;
    Q_z = readInt16(frame, 35) / 10000.0F;
    Q_w = readInt16(frame, 37) / 10000.0F;
    sample_stamp_ = stamp;
    return true;
}

int GY95t::read_gy95t()
{
    std::array<uint8_t, kFrameSize> frame{};
    bool has_frame = extractFrame(frame);
    if (!has_frame)
    {
        std::array<uint8_t, 256> read_buffer{};
        const int read_len = this->read(read_buffer.data(), read_buffer.size());
        if (read_len < 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            return 0;
        }
        if (read_len == 0)
        {
            return 0;
        }

        receive_stamp_ = pickerCarSensorNode_->now();
        receive_buffer_.insert(
            receive_buffer_.end(), read_buffer.begin(), read_buffer.begin() + read_len);
        has_frame = extractFrame(frame);
        if (!has_frame)
        {
            return 0;
        }
    }

    // 串口启动或调度延迟可能积压多帧，只发布最新完整帧，避免旧帧使用当前时间戳。
    std::array<uint8_t, kFrameSize> newer_frame{};
    while (extractFrame(newer_frame))
    {
        frame = newer_frame;
    }

    auto stamp = receive_stamp_ - rclcpp::Duration::from_seconds(time_offset_sec_);
    if (last_sample_stamp_.nanoseconds() != 0 && stamp <= last_sample_stamp_)
    {
        stamp = last_sample_stamp_ + rclcpp::Duration::from_nanoseconds(1);
    }
    last_sample_stamp_ = stamp;
    return parseFrame(frame, stamp) ? 1 : 0;
}

void GY95t::print()
{
    std::lock_guard<std::mutex> lock(data_mutex_);
    printf("------------IMU信息--------------\n");
    printf("翻滚角X: %.2f\n", roll);
    printf("俯仰角Y: %.2f\n", pitch);
    printf("偏航角Z: %.2f\n", yaw);
    printf("陀螺仪X: %.4f\n", GYRO_X);
    printf("陀螺仪Y: %.4f\n", GYRO_Y);
    printf("陀螺仪Z: %.4f\n", GYRO_Z);
}
