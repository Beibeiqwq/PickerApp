
#ifndef _CAR_FRONT_RANGE_H_
#define _CAR_FRONT_RANGE_H_

#include "rclcpp/rclcpp.hpp"
#include "sensor_msgs/msg/range.hpp"
#include "../../driver/range/dyp_range.hpp"
#include <tf2_ros/transform_broadcaster.h>
#include <tf2_ros/static_transform_broadcaster.h>
class PickerCarSensorNode;

class CarFrontRange
{
public:
    CarFrontRange(PickerCarSensorNode* pickerCarSensorNode);
    ~CarFrontRange();
    //void publish_static_tf();
    void publish_front_range_thread();
    int get_range();
    
private:

    PickerCarSensorNode* pickerCarSensorNode_;
    DYPRange dypRange_;
    bool is_busy_ = false;
    //std::shared_ptr<tf2_ros::StaticTransformBroadcaster> static_tf_broadcaster_;
    rclcpp::Publisher<sensor_msgs::msg::Range>::SharedPtr picker_car_front_range_publisher_;
};

#endif //_CAR_FRONT_RANGE_H_