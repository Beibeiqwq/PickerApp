#include "jy_901_serial.hpp"
#include "../../picker_car_sensor_node.hpp"
#include <rclcpp/rclcpp.hpp>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <cstring>

using namespace std::chrono_literals;

#define GY_95T_SERIAL_PORT "/dev/ttyCH9344USB7"
#define GY_95T_SERIAL_BAUDRATE 115200

JY901::JY901(PickerCarSensorNode *pickerCarSensorNode) : 
    pickerCarSensorNode_(pickerCarSensorNode),
    serial_port_(nullptr),
    running_(false),
    serial_port_name_(GY_95T_SERIAL_PORT),
    baud_rate_(GY_95T_SERIAL_BAUDRATE),
    total_frames_(0),
    valid_frames_(0),
    error_frames_(0)
{
    // 初始化成员变量
    ACC_X = ACC_Y = ACC_Z = 0.0;
    GYRO_X = GYRO_Y = GYRO_Z = 0.0;
    roll = pitch = yaw = 0.0;
    MAG_X = MAG_Y = MAG_Z = 0.0;
    Q_x = Q_y = Q_z = Q_w = 0.0;
    temperature = 0.0;
    leve = 0;
    
    new_accel_data_ = false;
    new_gyro_data_ = false;
    new_angle_data_ = false;
    new_mag_data_ = false;
    
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "开始初始化JY901 IMU模块");
    
    if (open_serial())
    {
        RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "串口打开成功，创建ROS2发布器");
        
        picker_car_imu_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::Imu>("/picker_car/imu", 10);
        picker_car_mag_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::MagneticField>("/picker_car/mag", 10);
        
        SetYawZero();
        
        running_ = true;
        serial_thread_ = std::thread(std::bind(&JY901::read_serial_thread, this));
        
        publish_timer_ = pickerCarSensorNode_->create_wall_timer(
            20ms,
            std::bind(&JY901::publish_imu_data, this)
        );
        
        RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "JY901 IMU模块初始化完成");
    }
    else
    {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "小车IMU模块初始化失败 - 串口打开失败");
    }
}

JY901::~JY901()
{
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "JY901 IMU模块析构");
    
    running_ = false;
    if (serial_thread_.joinable()) {
        serial_thread_.join();
    }
    
    close_serial();
    
    double success_rate = (total_frames_ > 0) ? 
        (static_cast<double>(valid_frames_) / total_frames_ * 100.0) : 0.0;
    
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), 
                "数据帧统计: 总帧数=%lu, 有效帧数=%lu, 错误帧数=%lu, 成功率=%.1f%%",
                total_frames_, valid_frames_, error_frames_, success_rate);
}

bool JY901::open_serial()
{
    try {
        serial_port_ = std::make_unique<serial::Serial>(
            serial_port_name_,
            baud_rate_,
            serial::Timeout::simpleTimeout(100)
        );
        
        if (serial_port_->isOpen()) {
            RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "成功打开串口: %s", serial_port_name_.c_str());
            return true;
        } else {
            RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "串口打开失败");
            return false;
        }
    } catch (const std::exception& e) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "串口异常: %s", e.what());
        return false;
    }
}

void JY901::close_serial()
{
    if (serial_port_) {
        try {
            serial_port_->close();
        } catch (const std::exception& e) {
            RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "关闭串口异常: %s", e.what());
        }
    }
}

void JY901::read_serial_thread()
{
    RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), "串口读取线程启动");
    
    uint8_t buffer[256];
    
    while (rclcpp::ok() && running_)
    {
        try {
            if (!serial_port_ || !serial_port_->isOpen()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1000));
                continue;
            }
            
            int bytes_read = serial_port_->read(buffer, sizeof(buffer));
            
            if (bytes_read > 0) {
                analyze_data_frames(buffer, bytes_read);
            }
            
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            
        } catch (const std::exception& e) {
            RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "串口读取异常: %s", e.what());
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    
    RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), "串口读取线程退出");
}

void JY901::analyze_data_frames(uint8_t* data, int length)
{
    int frame_count = 0;
    
    for (int i = 0; i <= length - 11; i++)
    {
        if (data[i] == 0x55 && (data[i+1] == 0x51 || data[i+1] == 0x52 || 
                                data[i+1] == 0x53 || data[i+1] == 0x54))
        {
            total_frames_++;
            
            uint8_t checksum = 0;
            for (int j = 0; j < 10; j++) {
                checksum += data[i + j];
            }
            
            if (checksum == data[i + 10])
            {
                valid_frames_++;
                frame_count++;
                
                const uint8_t* frame = &data[i];
                switch(data[i+1]) {
                    case 0x51:
                        process_acceleration_frame(frame);
                        break;
                    case 0x52:
                        process_gyro_frame(frame);
                        break;
                    case 0x53:
                        process_angle_frame(frame);
                        break;
                    case 0x54:
                        process_mag_frame(frame);
                        break;
                }
                
                i += 10;
            }
            else
            {
                error_frames_++;
            }
        }
    }
}

void JY901::process_acceleration_frame(const uint8_t* frame)
{
    std::lock_guard<std::mutex> lock(data_mutex_);
    
    short ax = (short)((frame[3] << 8) | frame[2]);
    short ay = (short)((frame[5] << 8) | frame[4]);
    short az = (short)((frame[7] << 8) | frame[6]);
    
    this->ACC_X = (float)ax / 32768.0f * 16.0f;
    this->ACC_Y = (float)ay / 32768.0f * 16.0f;
    this->ACC_Z = (float)az / 32768.0f * 16.0f;
    
    new_accel_data_ = true;
}

void JY901::process_gyro_frame(const uint8_t* frame)
{
    std::lock_guard<std::mutex> lock(data_mutex_);
    
    short gx = (short)((frame[3] << 8) | frame[2]);
    short gy = (short)((frame[5] << 8) | frame[4]);
    short gz = (short)((frame[7] << 8) | frame[6]);
    
    this->GYRO_X = (float)gx / 32768.0f * 2000.0f;
    this->GYRO_Y = (float)gy / 32768.0f * 2000.0f;
    this->GYRO_Z = (float)gz / 32768.0f * 2000.0f;
    
    new_gyro_data_ = true;
}

void JY901::process_angle_frame(const uint8_t* frame)
{
    std::lock_guard<std::mutex> lock(data_mutex_);
    
    short roll_val = (short)((frame[3] << 8) | frame[2]);
    short pitch_val = (short)((frame[5] << 8) | frame[4]);
    short yaw_val = (short)((frame[7] << 8) | frame[6]);
    
    this->roll = (float)roll_val / 32768.0f * 180.0f;
    this->pitch = (float)pitch_val / 32768.0f * 180.0f;
    this->yaw = (float)yaw_val / 32768.0f * 180.0f;
    
    new_angle_data_ = true;
}

void JY901::process_mag_frame(const uint8_t* frame)
{
    std::lock_guard<std::mutex> lock(data_mutex_);
    
    short mag_x = (short)((frame[3] << 8) | frame[2]);
    short mag_y = (short)((frame[5] << 8) | frame[4]);
    short mag_z = (short)((frame[7] << 8) | frame[6]);
    
    this->MAG_X = (float)mag_x;
    this->MAG_Y = (float)mag_y;
    this->MAG_Z = (float)mag_z;
    
    new_mag_data_ = true;
    
    auto mag_msg = std::make_unique<sensor_msgs::msg::MagneticField>();
    mag_msg->header.stamp = pickerCarSensorNode_->now();
    mag_msg->header.frame_id = "imu_link";
    
    mag_msg->magnetic_field.x = this->MAG_X * 0.000001f;
    mag_msg->magnetic_field.y = this->MAG_Y * 0.000001f;
    mag_msg->magnetic_field.z = this->MAG_Z * 0.000001f;
    
    picker_car_mag_publisher_->publish(std::move(mag_msg));
}

void JY901::publish_imu_data()
{
    if (!new_accel_data_ && !new_gyro_data_ && !new_angle_data_) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(data_mutex_);
    
    sensor_msgs::msg::Imu imu_msg;
    imu_msg.header.stamp = pickerCarSensorNode_->now();
    imu_msg.header.frame_id = "imu_link";
    
    tf2::Quaternion q;
    q.setRPY(this->roll * M_PI / 180.0f, 
             this->pitch * M_PI / 180.0f, 
             this->yaw * M_PI / 180.0f);
    
    imu_msg.orientation.x = q.x();
    imu_msg.orientation.y = q.y();
    imu_msg.orientation.z = q.z();
    imu_msg.orientation.w = q.w();
    
    imu_msg.linear_acceleration.x = this->ACC_X * 9.80665f;
    imu_msg.linear_acceleration.y = this->ACC_Y * 9.80665f;
    imu_msg.linear_acceleration.z = this->ACC_Z * 9.80665f;
    
    imu_msg.angular_velocity.x = this->GYRO_X * M_PI / 180.0f;
    imu_msg.angular_velocity.y = this->GYRO_Y * M_PI / 180.0f;
    imu_msg.angular_velocity.z = this->GYRO_Z * M_PI / 180.0f;
    
    imu_msg.orientation_covariance[0] = 1e6;
    imu_msg.orientation_covariance[4] = 1e6;
    imu_msg.orientation_covariance[8] = 1e-6;

    imu_msg.angular_velocity_covariance[0] = 1e6;
    imu_msg.angular_velocity_covariance[4] = 1e6;
    imu_msg.angular_velocity_covariance[8] = 1e-6;

    imu_msg.linear_acceleration_covariance[0] = 1e-2;
    imu_msg.linear_acceleration_covariance[4] = 1e-2;
    imu_msg.linear_acceleration_covariance[8] = 1e-2;
    
    picker_car_imu_publisher_->publish(imu_msg);
    
    new_accel_data_ = false;
    new_gyro_data_ = false;
    new_angle_data_ = false;
}

void JY901::SetYawZero()
{
    uint8_t cmd1[] = {0xFF, 0xAA, 0x52};
    
    try {
        size_t bytes_written = serial_port_->write(cmd1, sizeof(cmd1));
        
        if (bytes_written == sizeof(cmd1)) {
            RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "成功发送设定Yaw=0命令");
        }
        
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        
    } catch (const std::exception& e) {
        RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "发送Yaw重置命令异常: %s", e.what());
    }
}

int JY901::read_JY901()
{
    return 0;
}

void JY901::print()
{
    std::lock_guard<std::mutex> lock(data_mutex_);
    
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "------------IMU信息--------------");
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "翻滚角X:%.6f°", this->roll);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "俯仰角Y:%.6f°", this->pitch);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "偏航角Z:%.6f°", this->yaw);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "加速度X:%.6fg", this->ACC_X);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "加速度Y:%.6fg", this->ACC_Y);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "加速度Z:%.6fg", this->ACC_Z);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "陀螺仪X:%.6f°/s", this->GYRO_X);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "陀螺仪Y:%.6f°/s", this->GYRO_Y);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "陀螺仪Z:%.6f°/s", this->GYRO_Z);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "磁场X:%.0f", this->MAG_X);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "磁场Y:%.0f", this->MAG_Y);
    RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "磁场Z:%.0f", this->MAG_Z);
}