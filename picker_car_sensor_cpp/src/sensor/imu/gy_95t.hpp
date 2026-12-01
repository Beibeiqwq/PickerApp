#ifndef _GY_95T_H_
#define _GY_95T_H_

#include "rclcpp/rclcpp.hpp"
#include "../../driver/uart/cp_uart.hpp"

#include "sensor_msgs/msg/imu.hpp"
#include "geometry_msgs/msg/quaternion.hpp"

#include "tf2/LinearMath/Quaternion.h"
#include "tf2_geometry_msgs/tf2_geometry_msgs.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

class PickerCarSensorNode;

class GY95t : public CPUart
{
public:
    explicit GY95t(PickerCarSensorNode * pickerCarSensorNode);
    virtual ~GY95t();

    // ===== 原有接口（不破坏）=====
    int read_gy95t();
    void print();
    void publish_imu_thread();

    float get_roll()  { std::lock_guard<std::mutex> lock(data_mutex_); return roll; }
    float get_pitch() { std::lock_guard<std::mutex> lock(data_mutex_); return pitch; }
    float get_yaw()   { std::lock_guard<std::mutex> lock(data_mutex_); return yaw; }

    short get_acc_x() { std::lock_guard<std::mutex> lock(data_mutex_); return ACC_X; }
    short get_acc_y() { std::lock_guard<std::mutex> lock(data_mutex_); return ACC_Y; }
    short get_acc_z() { std::lock_guard<std::mutex> lock(data_mutex_); return ACC_Z; }

    short get_gyro_x() { std::lock_guard<std::mutex> lock(data_mutex_); return GYRO_X; }
    short get_gyro_y() { std::lock_guard<std::mutex> lock(data_mutex_); return GYRO_Y; }
    short get_gyro_z() { std::lock_guard<std::mutex> lock(data_mutex_); return GYRO_Z; }

    float get_leve() { std::lock_guard<std::mutex> lock(data_mutex_); return leve; }

private:
    bool extractFrame(std::array<uint8_t, 40> &frame);
    bool parseFrame(const std::array<uint8_t, 40> &frame, const rclcpp::Time &stamp);

private:
    // ===== ROS 相关 =====
    PickerCarSensorNode * pickerCarSensorNode_{nullptr};

    rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr
        picker_car_imu_publisher_;

    std::atomic_bool running_{false};
    std::thread publish_thread_;
    std::vector<uint8_t> receive_buffer_;
    rclcpp::Time receive_stamp_{0, 0, RCL_ROS_TIME};
    rclcpp::Time sample_stamp_{0, 0, RCL_ROS_TIME};
    rclcpp::Time last_sample_stamp_{0, 0, RCL_ROS_TIME};
    std::mutex data_mutex_;

    // ===== IMU 原始数据 =====
    float ACC_X{0.0f};       // 加速度原始数据X
    float ACC_Y{0.0f};       // 加速度原始数据Y
    float ACC_Z{0.0f};       // 加速度原始数据Z
    float GYRO_X{0.0f};      // 陀螺仪原始数据X
    float GYRO_Y{0.0f};      // 陀螺仪原始数据Y
    float GYRO_Z{0.0f};      // 陀螺仪原始数据Z
    float roll{0.0f};        // 翻滚角
    float pitch{0.0f};       // 俯仰角
    float yaw{0.0f};         // 偏航角（原始，地磁）
    short leve{0};            // 磁场校准精度
    float temperature{0.0f}; // 温度
    float MAG_X{0.0f};       // 磁场原始数据X
    float MAG_Y{0.0f};       // 磁场原始数据Y
    float MAG_Z{0.0f};       // 磁场原始数据Z
    float Q_x{0.0f};
    float Q_y{0.0f};
    float Q_z{0.0f};
    float Q_w{1.0f};

    double time_offset_sec_{0.0};
    double gyro_z_bias_rad_s_{0.0};
    double gyro_z_scale_{1.0};
    double roll_pitch_variance_{1e6};
    double yaw_variance_{0.01};
    double gyro_xy_variance_{0.0001};
    double gyro_z_variance_{0.0001};
    double accel_variance_{0.01};
};

#endif  // _GY_95T_H_
