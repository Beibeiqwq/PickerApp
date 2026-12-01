
#ifndef _YZ_UHF_LEFT_H_
#define _YZ_UHF_LEFT_H_

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"
#include "../../driver/rfid/yz_uhf.hpp"

class PickerCarSensorNode;

class YZUhfLeft
{
public:
    YZUhfLeft(PickerCarSensorNode* pickerCarSensorNode);
    ~YZUhfLeft();

    void publish_rfid_left_thread();

private:

    PickerCarSensorNode* pickerCarSensorNode_;
    YZUhf yzUhf_;

    rclcpp::Publisher<std_msgs::msg::String>::SharedPtr picker_car_rfid_left_publisher_;
};


#endif //_YZ_UHF_LEFT_H_
