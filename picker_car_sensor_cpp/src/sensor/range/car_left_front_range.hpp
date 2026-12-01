
#ifndef _CAR_LEFT_FRONT_RANGE_H_
#define _CAR_LEFT_FRONT_RANGE_H_

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/range.hpp"
#include "../../driver/range/dyp_range.hpp"
#include <tf2_ros/static_transform_broadcaster.h>
class PickerCarSensorNode;

class CarLeftFrontRange
{
public:
    CarLeftFrontRange(PickerCarSensorNode* pickerCarSensorNode);
    ~CarLeftFrontRange();
    void publish_left_front_range_thread();
    int get_range();

private:

    PickerCarSensorNode* pickerCarSensorNode_;
    DYPRange dypRange_;
    bool is_busy_ = false;
    rclcpp::Publisher<sensor_msgs::msg::Range>::SharedPtr picker_car_left_front_range_publisher_;
};

#endif //_CAR_LEFT_FRONT_RANGE_H_