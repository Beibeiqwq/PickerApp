#ifndef JY_901_SERIAL_HPP
#define JY_901_SERIAL_HPP

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/imu.hpp"
#include "sensor_msgs/msg/magnetic_field.hpp"
#include "geometry_msgs/msg/quaternion.hpp"
#include "tf2/LinearMath/Quaternion.h"
#include "tf2_geometry_msgs/tf2_geometry_msgs.hpp"

#include <serial/serial.h>
#include <vector>
#include <thread>
#include <mutex>
#include <atomic>
#include <memory>

class PickerCarSensorNode;

class JY901
{
public:
    JY901(PickerCarSensorNode *pickerCarSensorNode);
    ~JY901();

    // 成员变量
    float ACC_X, ACC_Y, ACC_Z;
    float GYRO_X, GYRO_Y, GYRO_Z;
    float roll, pitch, yaw;
    float MAG_X, MAG_Y, MAG_Z;
    float Q_x, Q_y, Q_z, Q_w;
    float temperature;
    int leve;
    
    // 成员函数
    int read_JY901();
    void print();

private:
    // 串口操作
    bool open_serial();
    void close_serial();
    
    // 数据处理
    void read_serial_thread();
    void analyze_data_frames(uint8_t* data, int length);
    void process_acceleration_frame(const uint8_t* frame);
    void process_gyro_frame(const uint8_t* frame);
    void process_angle_frame(const uint8_t* frame);
    void process_mag_frame(const uint8_t* frame);
    void publish_imu_data();
    void SetYawZero();
    
    // ROS2相关
    PickerCarSensorNode *pickerCarSensorNode_;
    rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr picker_car_imu_publisher_;
    rclcpp::Publisher<sensor_msgs::msg::MagneticField>::SharedPtr picker_car_mag_publisher_;
    
    // serial 库对象
    std::unique_ptr<serial::Serial> serial_port_;
    
    // 线程控制
    std::thread serial_thread_;
    std::atomic<bool> running_;
    std::mutex data_mutex_;
    
    // 串口配置
    std::string serial_port_name_;
    int baud_rate_;
    
    // 数据标志
    bool new_accel_data_;
    bool new_gyro_data_;
    bool new_angle_data_;
    bool new_mag_data_;
    
    // 定时器
    rclcpp::TimerBase::SharedPtr publish_timer_;
    
    // 统计数据
    unsigned long total_frames_;
    unsigned long valid_frames_;
    unsigned long error_frames_;
};

#endif //_JY_901_H_