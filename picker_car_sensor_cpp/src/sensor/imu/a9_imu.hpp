#ifndef _A9_IMU_H_
#define _A9_IMU_H_

#include "rclcpp/rclcpp.hpp"
#include "../../driver/uart/cp_uart.hpp"
#include "../../../../common/config/pconfig.hpp"
#include "sensor_msgs/msg/imu.hpp"
#include "geometry_msgs/msg/quaternion.hpp"

#include "tf2/LinearMath/Quaternion.h"
#include "tf2_geometry_msgs/tf2_geometry_msgs.hpp"

#include "std_srvs/srv/trigger.hpp"

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

class PickerCarSensorNode;

class A9Imu : public CPUart
{
public:
    explicit A9Imu(PickerCarSensorNode * pickerCarSensorNode);
    virtual ~A9Imu();

    // ===== 主要接口 =====
    int read_a9_imu();
    void publish_imu_thread();
    void print();

    // ===== 获取数据接口 =====
    float get_roll()  { std::lock_guard<std::mutex> lk(data_mtx_); return angle_degree_[0]; }
    float get_pitch() { std::lock_guard<std::mutex> lk(data_mtx_); return angle_degree_[1]; }
    float get_yaw()   { std::lock_guard<std::mutex> lk(data_mtx_); return angle_degree_[2]; }

    float get_acc_x() { std::lock_guard<std::mutex> lk(data_mtx_); return acceleration_[0]; }
    float get_acc_y() { std::lock_guard<std::mutex> lk(data_mtx_); return acceleration_[1]; }
    float get_acc_z() { std::lock_guard<std::mutex> lk(data_mtx_); return acceleration_[2]; }

    float get_gyro_x() { std::lock_guard<std::mutex> lk(data_mtx_); return angular_velocity_[0]; }
    float get_gyro_y() { std::lock_guard<std::mutex> lk(data_mtx_); return angular_velocity_[1]; }
    float get_gyro_z() { std::lock_guard<std::mutex> lk(data_mtx_); return angular_velocity_[2]; }

    float get_mag_x() { std::lock_guard<std::mutex> lk(data_mtx_); return magnetometer_[0]; }
    float get_mag_y() { std::lock_guard<std::mutex> lk(data_mtx_); return magnetometer_[1]; }
    float get_mag_z() { std::lock_guard<std::mutex> lk(data_mtx_); return magnetometer_[2]; }

    double get_timestamp() { std::lock_guard<std::mutex> lk(data_mtx_); return timestamp_; }

private:
    // ===== 服务回调 =====
    void zeroYawCallback(
        const std::shared_ptr<std_srvs::srv::Trigger::Request>,
        std::shared_ptr<std_srvs::srv::Trigger::Response> response);

    // ===== CRC校验 =====
    uint16_t crc16_modbus(const uint8_t* data, size_t len);

    // ===== 解析浮点数 =====
    std::vector<float> parse_floats_little_endian(const std::vector<uint8_t>& bytes);

    // ===== 数据处理 =====
    void process_frame_0x2c(const std::vector<uint8_t>& frame_data);
    void process_frame_0x14(const std::vector<uint8_t>& frame_data);
    void flush_and_publish();

private:
    // ===== ROS 相关 =====
    PickerCarSensorNode * pickerCarSensorNode_{nullptr};

    rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr
        picker_car_imu_publisher_;

    rclcpp::Service<std_srvs::srv::Trigger>::SharedPtr
        imu_zero_srv_;

    // ===== IMU 发布线程控制 =====
    std::atomic_bool running_{false};
    std::thread imu_thread_;

    // ===== 并发保护（解析线程 / service 回调 / getter）=====
    mutable std::mutex data_mtx_;

    // ===== A9 IMU 数据 =====
    double timestamp_{0.0};               // 时间戳 (秒)
    float angular_velocity_[3]{0,0,0};    // 角速度 (rad/s)
    float acceleration_[3]{0,0,0};        // 加速度 (m/s^2)（你后面按需决定是否归一化）
    float magnetometer_[3]{0,0,0};        // 磁力计数据
    float angle_degree_[3]{0,0,0};        // 欧拉角 (度)

    // ===== 帧处理状态 =====
    std::vector<uint8_t> buffer_;
    int frame_key_{0};
    bool pub_flag_[2]{true, true};        // [0] for 0x2c, [1] for 0x14

    // ===== yaw 零偏（持久化）=====
    double yaw_offset_{0.0};              // 单位：deg
    bool has_yaw_offset_{false};

    // ===== 防止 read_a9_imu() 被并发调用（可选）=====
    std::atomic_bool is_busy_{false};
};

#endif  // _A9_IMU_H_
