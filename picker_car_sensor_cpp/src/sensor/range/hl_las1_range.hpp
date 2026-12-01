#ifndef _HL_LAS1_RANGE_H_
#define _HL_LAS1_RANGE_H_

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/range.hpp>
#include <picker_interfaces/srv/change_hl_las1_baud_rate.hpp>
#include <picker_interfaces/srv/change_hl_las1_slave_id.hpp>

#include <memory>
#include <mutex>

#include "../../driver/range/hl_las1.hpp"

class PickerCarSensorNode;

class HlLas1Range
{
public:
    explicit HlLas1Range(PickerCarSensorNode *picker_car_sensor_node);
    ~HlLas1Range();
    void publish_range_thread();
    int get_range();

private:
    void on_change_slave_id(
        const std::shared_ptr<picker_interfaces::srv::ChangeHlLas1SlaveId::Request> request,
        std::shared_ptr<picker_interfaces::srv::ChangeHlLas1SlaveId::Response> response);
    void on_change_baud_rate(
        const std::shared_ptr<picker_interfaces::srv::ChangeHlLas1BaudRate::Request> request,
        std::shared_ptr<picker_interfaces::srv::ChangeHlLas1BaudRate::Response> response);

    PickerCarSensorNode *picker_car_sensor_node_;
    HlLas1 hl_las1_;
    std::mutex serial_mutex_;
    rclcpp::Publisher<sensor_msgs::msg::Range>::SharedPtr range_publisher_;
    rclcpp::Service<picker_interfaces::srv::ChangeHlLas1SlaveId>::SharedPtr
        change_slave_id_service_;
    rclcpp::Service<picker_interfaces::srv::ChangeHlLas1BaudRate>::SharedPtr
        change_baud_rate_service_;
};

#endif // _HL_LAS1_RANGE_H_
