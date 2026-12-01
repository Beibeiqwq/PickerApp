// #ifndef _JY_901_H_
// #define _JY_901_H_

// #include "rclcpp/rclcpp.hpp"
// #include "../../driver/uart/cp_uart.hpp"
// #include "sensor_msgs/msg/imu.hpp"
// #include "sensor_msgs/msg/magnetic_field.hpp"
// #include "geometry_msgs/msg/quaternion.hpp"
// #include "tf2/LinearMath/Quaternion.h"
// #include "tf2_geometry_msgs/tf2_geometry_msgs.hpp"

// #include <serial/serial.h>
// class PickerCarSensorNode;

// class JY901 : public CPUart
// {
// public:
//     JY901(PickerCarSensorNode *pickerCarSensorNode);
//     ~JY901();

//     // 成员变量
//     float ACC_X, ACC_Y, ACC_Z;
//     float GYRO_X, GYRO_Y, GYRO_Z;
//     float roll, pitch, yaw;
//     float MAG_X, MAG_Y, MAG_Z;
//     float Q_x, Q_y, Q_z, Q_w;
//     float temperature;
//     int leve;
    
//     // 成员函数
//     int read_JY901();
//     void print();

// private:
//     void read_serial_thread();
//     void analyze_data_frames(uint8_t* data, int length);
//     void process_acceleration_frame(uint8_t* frame);
//     void process_gyro_frame(uint8_t* frame);
//     void process_angle_frame(uint8_t* frame);
//     void process_mag_frame(uint8_t* frame);
//     void publish_imu_data();
//     void SetYawZero();
//     PickerCarSensorNode *pickerCarSensorNode_;
//     rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr picker_car_imu_publisher_;
//     rclcpp::Publisher<sensor_msgs::msg::MagneticField>::SharedPtr picker_car_mag_publisher_;
    
//     unsigned char frame_buffer[40];
//     bool is_busy_ = false;
//     bool new_accel_data_ = false;
//     bool new_gyro_data_ = false;
//     bool new_angle_data_ = false;
//     bool new_mag_data_ = false;
// };

// #endif //_JY_901_H_