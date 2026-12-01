#ifndef _PICKER_CAR_SENSOR_NODE_H_
#define _PICKER_CAR_SENSOR_NODE_H_

#include "./sensor/range/car_front_range.hpp"
#include "./sensor/range/car_rear_range.hpp"
#include "./sensor/range/car_left_front_range.hpp"
#include "./sensor/range/car_left_rear_range.hpp"
#include "./sensor/range/car_right_front_range.hpp"
#include "./sensor/range/car_right_rear_range.hpp"
#include "./sensor/range/hl_las1_range.hpp"
#include "./sensor/imu/gy_95t.hpp"
#include "./sensor/battery/h56_coulometer.hpp"
#include "./sensor/weigh/sj101m.hpp"
#include "./sensor/remote_control/infrared_knA009.hpp"
#include "./sensor/rfid/yz_uhf_left.hpp"
#include "./sensor/rfid/yz_uhf_right.hpp"
#include "./sensor/rfid/rfid_node.hpp"
//#include "./sensor/imu/jy_901.hpp"
//#include "./sensor/imu/jy_901_serial.hpp"

#include "picker_interfaces/srv/picker_car_sensor_interface.hpp"
#include "picker_interfaces/srv/sj101_m_command.hpp"
#include <tf2_ros/static_transform_broadcaster.h>
using picker_interfaces::srv::PickerCarSensorInterface;
using picker_interfaces::srv::SJ101MCommand;

class PickerCarSensorNode : public rclcpp::Node
{
private:
    // CarFrontRange carFrontRange_;
    // CarRearRange carRearRange_;
    // CarLeftFrontRange carLeftFrontRange_;
    //CarLeftRearRange carLeftRearRange_;
    HlLas1Range hlLas1Range_;
    // CarRightFrontRange carRightFrontRange_;
    // CarRightRearRange carRightRearRange_;
    GY95t gy95t_imu_;
    H56Coulometer h56Coulometer_; //电池
    SJ101m sj101m_;  // 称重
    //InfraredKnA009 infraredKnA009_; // 远程控制
    RfidNode rfidNode_;
    //YZUhfLeft yzUhfLeft_; //RFID
    //YZUhfRight yzUhfRight_;
    //JY901 jy901_imu_;
    //JY901 jy901_imu_serial_;

    rclcpp::Service<PickerCarSensorInterface>::SharedPtr car_sensor_server_;
    rclcpp::Service<SJ101MCommand>::SharedPtr sj101m_command_server_;
    std::unique_ptr<tf2_ros::StaticTransformBroadcaster> imu_static_tf_broadcaster_;

    void on_sensor_request(const std::shared_ptr<PickerCarSensorInterface::Request> request,
                           std::shared_ptr<PickerCarSensorInterface::Response> response);
    void on_sj101m_command_request(const std::shared_ptr<SJ101MCommand::Request> request,
                                   std::shared_ptr<SJ101MCommand::Response> response);
    void publishImuStaticTransform();
    void printParameters();

public:
    PickerCarSensorNode();
    ~PickerCarSensorNode();
};

#endif //_PICKER_CAR_SENSOR_NODE_H_
