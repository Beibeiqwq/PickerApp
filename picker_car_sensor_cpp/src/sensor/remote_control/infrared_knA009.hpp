#ifndef INFRARED_KNA009_HPP
#define INFRARED_KNA009_HPP

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/u_int8.hpp"
#include <serial/serial.h>
#include <memory>

class PickerCarSensorNode;

class InfraredKnA009
{
public:
    InfraredKnA009(PickerCarSensorNode *pickerCarSensorNode);
    ~InfraredKnA009();

    int read_code(uint32_t *code);

private:
    bool open_serial();
    void publish_remote_control_thread();
    
    PickerCarSensorNode *pickerCarSensorNode_;
    std::unique_ptr<serial::Serial> serial_port_;
    
    rclcpp::Publisher<std_msgs::msg::UInt8>::SharedPtr picker_car_remote_control_publisher_;
};

#endif // INFRARED_KNA009_HPP