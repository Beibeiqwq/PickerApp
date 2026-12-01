// #include "jy_901.hpp"
// #include "../../picker_car_sensor_node.hpp"
// #include <rclcpp/rclcpp.hpp>

// #define GY_95T_SERIAL_PORT "/dev/ttyCH9344USB7"
// #define GY_95T_SERIAL_BAUDRATE 115200

// JY901::JY901(PickerCarSensorNode *pickerCarSensorNode) : CPUart(GY_95T_SERIAL_PORT, GY_95T_SERIAL_BAUDRATE),
//                                                    pickerCarSensorNode_(pickerCarSensorNode)
// {
//     // 初始化成员变量
//     ACC_X = ACC_Y = ACC_Z = 0.0;
//     GYRO_X = GYRO_Y = GYRO_Z = 0.0;
//     roll = pitch = yaw = 0.0;
//     MAG_X = MAG_Y = MAG_Z = 0.0;
//     Q_x = Q_y = Q_z = Q_w = 0.0;
//     temperature = 0.0;
//     leve = 0;
    
//     new_accel_data_ = false;
//     new_gyro_data_ = false;
//     new_angle_data_ = false;
//     new_mag_data_ = false;
    
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "开始初始化JY901 IMU模块");
    
//     if (this->is_ready())
//     {
//         RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "串口打开成功，创建ROS2发布器");
        
//         picker_car_imu_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::Imu>("/picker_car/imu", 10);
//         picker_car_mag_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::MagneticField>("/picker_car/mag", 10);
//         SetYawZero();
//         RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "启动串口读取线程");
//         std::thread(std::bind(&JY901::read_serial_thread, this)).detach();
        
//         RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "JY901 IMU模块初始化完成");
//     }
//     else
//     {
//         RCLCPP_ERROR(pickerCarSensorNode_->get_logger(), "小车IMU模块初始化失败 - 串口打开失败");
//     }
// }

// JY901::~JY901()
// {
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "JY901 IMU模块析构");
// }
// void JY901::SetYawZero()
// {
//     uint8_t cmd1[] = {0xFF, 0xAA, 0x52};
//     int result = this->write(cmd1, sizeof(cmd1));
    
//     if (result == sizeof(cmd1)) {
//         RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "成功发送 %d 字节\n 设定Yaw=0", result);
//     } else {
//         RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "发送失败，实际发送 %d 字节\n", result);
//     }
// }
// void JY901::read_serial_thread()
// {
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "串口读取线程启动");
    
//     uint8_t buffer[256];
//     rclcpp::Rate rate(50); // 200Hz检查频率

//     while (rclcpp::ok())
//     {
//         // 一次性读取所有可用数据
//         int bytes_read = this->read(buffer, sizeof(buffer));
        
//         if (bytes_read > 0)
//         {
//             RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), "读取到 %d 字节数据", bytes_read);
            
//             // 分析数据帧
//             analyze_data_frames(buffer, bytes_read);
//         }
        
//         // 无论是否有新数据，都定期发布（避免数据不完整时卡住）
//         publish_imu_data();
        
//         rate.sleep();
//     }
    
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "串口读取线程退出");
// }

// void JY901::analyze_data_frames(uint8_t* data, int length)
// {
//     int frame_count = 0;
    
//     for (int i = 0; i <= length - 10; i++) // 11字节一帧
//     {
//         if (i + 10 >= length) break;
//         if (data[i] == 0x55 && (data[i+1] == 0x51 || data[i+1] == 0x52 || data[i+1] == 0x53 || data[i+1] == 0x54))
//         {
//             // 找到一帧数据
//             frame_count++;
            
//             uint8_t data_type = data[i+1];
            
//             // 计算校验和
//             uint8_t checksum = 0;
//             for (int j = 0; j < 10; j++) {
//                 checksum += data[i+j];
//             }
            
//             if (checksum == data[i+10])
//             {
//                 // 校验通过，处理数据
//                 switch(data_type) {
//                     case 0x51: // 加速度数据
//                         process_acceleration_frame(data + i);
//                         break;
//                     case 0x52: // 角速度数据
//                         process_gyro_frame(data + i);
//                         break;
//                     case 0x53: // 角度数据
//                         process_angle_frame(data + i);
//                         break;
//                     case 0x54: // 磁力计数据
//                         process_mag_frame(data + i);
//                         break;
//                 }
//             }
//             else
//             {
//                 RCLCPP_WARN(pickerCarSensorNode_->get_logger(), "数据类型 0x%02X 校验和错误", data_type);
//             }
            
//             i += 10; // 跳过这一帧
//         }
//     }
    
//     if (frame_count > 0)
//     {
//         RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), "处理了 %d 个数据帧", frame_count);
//     }
// }

// void JY901::process_acceleration_frame(uint8_t* frame)
// {
//     short ax = (short)((frame[3] << 8) | frame[2]);
//     short ay = (short)((frame[5] << 8) | frame[4]);
//     short az = (short)((frame[7] << 8) | frame[6]);
    
//     // 修正转换公式：根据您的静止数据，应该是小端模式
//     this->ACC_X = (float)ax / 32768.0f * 16.0f;
//     this->ACC_Y = (float)ay / 32768.0f * 16.0f;
//     this->ACC_Z = (float)az / 32768.0f * 16.0f;
    
//     new_accel_data_ = true;
    
//     RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), 
//                 "加速度原始值: ax=%d, ay=%d, az=%d", ax, ay, az);
//     RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), 
//                 "加速度更新 - X:%.6fg, Y:%.6fg, Z:%.6fg", 
//                 this->ACC_X, this->ACC_Y, this->ACC_Z);
// }

// void JY901::process_gyro_frame(uint8_t* frame)
// {
//     short gx = (short)((frame[3] << 8) | frame[2]);
//     short gy = (short)((frame[5] << 8) | frame[4]);
//     short gz = (short)((frame[7] << 8) | frame[6]);
    
//     // 修正转换公式
//     this->GYRO_X = (float)gx / 32768.0f * 2000.0f;
//     this->GYRO_Y = (float)gy / 32768.0f * 2000.0f;
//     this->GYRO_Z = (float)gz / 32768.0f * 2000.0f;
    
//     new_gyro_data_ = true;
    
//     RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), 
//                 "角速度原始值: gx=%d, gy=%d, gz=%d", gx, gy, gz);
//     RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), 
//                 "角速度更新 - X:%.6f°/s, Y:%.6f°/s, Z:%.6f°/s", 
//                 this->GYRO_X, this->GYRO_Y, this->GYRO_Z);
// }

// void JY901::process_angle_frame(uint8_t* frame)
// {
//     short roll_val = (short)((frame[3] << 8) | frame[2]);
//     short pitch_val = (short)((frame[5] << 8) | frame[4]);
//     short yaw_val = (short)((frame[7] << 8) | frame[6]);
    
//     // 修正转换公式：根据您的静止数据调整
//     this->roll = (float)roll_val / 32768.0f * 180.0f;
//     this->pitch = (float)pitch_val / 32768.0f * 180.0f;
//     this->yaw = (float)yaw_val / 32768.0f * 180.0f;
    
//     new_angle_data_ = true;
    
//     RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), 
//                 "角度原始值: roll=%d, pitch=%d, yaw=%d", roll_val, pitch_val, yaw_val);
//     RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), 
//                 "角度更新 - Roll:%.6f°, Pitch:%.6f°, Yaw:%.6f°", 
//                 this->roll, this->pitch, this->yaw);
// }

// void JY901::process_mag_frame(uint8_t* frame)
// {
//     short mag_x = (short)((frame[3] << 8) | frame[2]);
//     short mag_y = (short)((frame[5] << 8) | frame[4]);
//     short mag_z = (short)((frame[7] << 8) | frame[6]);
    
//     this->MAG_X = (float)mag_x;
//     this->MAG_Y = (float)mag_y;
//     this->MAG_Z = (float)mag_z;
    
//     new_mag_data_ = true;
    
//     // 单独发布磁力计数据
//     sensor_msgs::msg::MagneticField mag_msg;
//     mag_msg.header.stamp = pickerCarSensorNode_->now();
//     mag_msg.header.frame_id = "imu_link";
    
//     // 转换为特斯拉 (假设原始单位是微特斯拉)
//     mag_msg.magnetic_field.x = this->MAG_X * 0.000001f;
//     mag_msg.magnetic_field.y = this->MAG_Y * 0.000001f;
//     mag_msg.magnetic_field.z = this->MAG_Z * 0.000001f;
    
//     picker_car_mag_publisher_->publish(mag_msg);
    
//     RCLCPP_DEBUG(pickerCarSensorNode_->get_logger(), 
//                 "磁力计更新 - X:%.0f, Y:%.0f, Z:%.0f (已单独发布)", 
//                 this->MAG_X, this->MAG_Y, this->MAG_Z);
// }

// void JY901::publish_imu_data()
// {
//     static int publish_count = 0;
//     publish_count++;
    
//     sensor_msgs::msg::Imu imu_msg;
//     imu_msg.header.stamp = pickerCarSensorNode_->now();
//     imu_msg.header.frame_id = "imu_link";
    
//     // 填充四元数（从欧拉角转换）
//     tf2::Quaternion q;
//     q.setRPY(this->roll * M_PI / 180.0f, 
//              this->pitch * M_PI / 180.0f, 
//              this->yaw * M_PI / 180.0f);
    
//     imu_msg.orientation.x = q.x();
//     imu_msg.orientation.y = q.y();
//     imu_msg.orientation.z = q.z();
//     imu_msg.orientation.w = q.w();
    
//     // 填充线性加速度 (g -> m/s²)
//     imu_msg.linear_acceleration.x = this->ACC_X * 9.80665f;
//     imu_msg.linear_acceleration.y = this->ACC_Y * 9.80665f;
//     imu_msg.linear_acceleration.z = this->ACC_Z * 9.80665f;
    
//     // 填充角速度 (°/s -> rad/s)
//     imu_msg.angular_velocity.x = this->GYRO_X * M_PI / 180.0f;
//     imu_msg.angular_velocity.y = this->GYRO_Y * M_PI / 180.0f;
//     imu_msg.angular_velocity.z = this->GYRO_Z * M_PI / 180.0f;
    
//     // 设置协方差矩阵（对角线）
//     // for (int i = 0; i < 9; i++) {
//     //     imu_msg.orientation_covariance[i] = (i % 4 == 0) ? 0.01f : 0.0f;
//     //     imu_msg.linear_acceleration_covariance[i] = (i % 4 == 0) ? 0.01f : 0.0f;
//     //     imu_msg.angular_velocity_covariance[i] = (i % 4 == 0) ? 0.01f : 0.0f;
//     // }
//     imu_msg.orientation_covariance[0] = 1e6; //Three-axis attitude covariance matrix //三轴姿态协方差矩阵
//     imu_msg.orientation_covariance[4] = 1e6;
//     imu_msg.orientation_covariance[8] = 1e-6;

//     imu_msg.angular_velocity_covariance[0] = 1e6; //Triaxial angular velocity covariance matrix //三轴角速度协方差矩阵
//     imu_msg.angular_velocity_covariance[4] = 1e6;
//     imu_msg.angular_velocity_covariance[8] = 1e-6;

//     // 发布综合IMU数据
//     picker_car_imu_publisher_->publish(imu_msg);
    
//     // 每50次发布输出一次详细信息
//     // if (publish_count % 50 == 0)
//     // {
//     //     // RCLCPP_INFO(pickerCarSensorNode_->get_logger(), 
//     //     //            "IMU数据[%d] - 姿态(%.2f,%.2f,%.2f)° 加速度(%.6f,%.6f,%.6f)g 角速度(%.6f,%.6f,%.6f)°/s",
//     //     //            publish_count,
//     //     //            this->roll, this->pitch, this->yaw,
//     //     //            this->ACC_X, this->ACC_Y, this->ACC_Z,
//     //     //            this->GYRO_X, this->GYRO_Y, this->GYRO_Z);
        
//     //     // RCLCPP_INFO(pickerCarSensorNode_->get_logger(),
//     //     //            "发布数据 - 线加速度(%.6f,%.6f,%.6f)m/s² 角速度(%.6f,%.6f,%.6f)rad/s 四元数(%.6f,%.6f,%.6f,%.6f)",
//     //     //            imu_msg.linear_acceleration.x, imu_msg.linear_acceleration.y, imu_msg.linear_acceleration.z,
//     //     //            imu_msg.angular_velocity.x, imu_msg.angular_velocity.y, imu_msg.angular_velocity.z,
//     //     //            imu_msg.orientation.x, imu_msg.orientation.y, imu_msg.orientation.z, imu_msg.orientation.w);
//     // }
// }

// int JY901::read_JY901()
// {
//     if (is_busy_) return 0;
//     is_busy_ = true;

//     uint8_t buffer[128];
//     int result = 0;

//     int bytes_read = this->read(buffer, sizeof(buffer));
//     if (bytes_read > 0)
//     {
//         analyze_data_frames(buffer, bytes_read);
//         result = 1;
//     }

//     is_busy_ = false;
//     return result;
// }

// void JY901::print()
// {
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "------------IMU信息--------------");
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "翻滚角X:%.6f°", this->roll);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "俯仰角Y:%.6f°", this->pitch);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "偏航角Z:%.6f°", this->yaw);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "加速度X:%.6fg", this->ACC_X);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "加速度Y:%.6fg", this->ACC_Y);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "加速度Z:%.6fg", this->ACC_Z);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "陀螺仪X:%.6f°/s", this->GYRO_X);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "陀螺仪Y:%.6f°/s", this->GYRO_Y);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "陀螺仪Z:%.6f°/s", this->GYRO_Z);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "磁场X:%.0f", this->MAG_X);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "磁场Y:%.0f", this->MAG_Y);
//     RCLCPP_INFO(pickerCarSensorNode_->get_logger(), "磁场Z:%.0f", this->MAG_Z);
// }