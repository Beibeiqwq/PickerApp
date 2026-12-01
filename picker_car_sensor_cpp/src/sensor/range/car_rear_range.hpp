
#ifndef _CAR_REAR_RANGE_H_
#define _CAR_REAR_RANGE_H_

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/range.hpp"
#include "../../driver/range/dyp_range.hpp"
#include <tf2_ros/transform_broadcaster.h>
#include <tf2_ros/static_transform_broadcaster.h>
class PickerCarSensorNode;

class CarRearRange
{
public:
    CarRearRange(PickerCarSensorNode* pickerCarSensorNode);
    ~CarRearRange();
    void publish_rear_range_thread();
    int get_range();

private:

    PickerCarSensorNode* pickerCarSensorNode_;
    DYPRange dypRange_;
    bool is_busy_ = false;
    rclcpp::Publisher<sensor_msgs::msg::Range>::SharedPtr picker_car_rear_range_publisher_;
};

#endif //_CAR_REAR_RANGE_H_