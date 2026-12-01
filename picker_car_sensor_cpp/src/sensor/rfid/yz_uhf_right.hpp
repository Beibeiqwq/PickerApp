
#ifndef _YZ_UHF_RIGHT_H_
#define _YZ_UHF_RIGHT_H_

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"
#include "../../driver/rfid/yz_uhf.hpp"

class PickerCarSensorNode;

class YZUhfRight
{
public:
    YZUhfRight(PickerCarSensorNode* pickerCarSensorNode);
    ~YZUhfRight();

    void publish_rfid_right_thread();

private:

    PickerCarSensorNode* pickerCarSensorNode_;
    YZUhf yzUhf_;

    rclcpp::Publisher<std_msgs::msg::String>::SharedPtr picker_car_rfid_right_publisher_;
};


#endif //_YZ_UHF_RIGHT_H_
