#include "hl_las1_range.hpp"
#include "../../picker_car_sensor_node.hpp"
#include "../../../../common/config/pconfig.hpp"

#include <cstdio>
#include <functional>
#include <string>
#include <thread>

HlLas1Range::HlLas1Range(PickerCarSensorNode *picker_car_sensor_node)
    : picker_car_sensor_node_(picker_car_sensor_node),
      hl_las1_(PConfig::get_pconfig()->car_H1las_range_serial_name,
               PConfig::get_pconfig()->car_front_range_serial_baud_rate,
               PConfig::get_pconfig()->car_front_range_slave_id)
{
    change_slave_id_service_ =
        picker_car_sensor_node_->create_service<picker_interfaces::srv::ChangeHlLas1SlaveId>(
            "/picker_car/hl_las1/change_slave_id",
            std::bind(&HlLas1Range::on_change_slave_id, this,
                      std::placeholders::_1, std::placeholders::_2));
    change_baud_rate_service_ =
        picker_car_sensor_node_->create_service<picker_interfaces::srv::ChangeHlLas1BaudRate>(
            "/picker_car/hl_las1/change_baud_rate",
            std::bind(&HlLas1Range::on_change_baud_rate, this,
                      std::placeholders::_1, std::placeholders::_2));

    std::string error;
    if (hl_las1_.open(error))
    {
        range_publisher_ = picker_car_sensor_node_->create_publisher<sensor_msgs::msg::Range>(
            "/picker_car/front_range", 10);
        std::thread(std::bind(&HlLas1Range::publish_range_thread, this)).detach();
    }
    else
    {
        std::printf("HL-LAS1 测距模块初始化失败: %s\n", error.c_str());
    }
}

HlLas1Range::~HlLas1Range()
{
}

void HlLas1Range::publish_range_thread()
{
    rclcpp::Rate rate(20);

    while (rclcpp::ok())
    {
        const int value = get_range();
        if (value > 0)
        {
            sensor_msgs::msg::Range message;
            message.range = value / 1000.0;
            message.header.stamp = picker_car_sensor_node_->now();
            message.header.frame_id = "car_front_range_link";
            message.radiation_type = sensor_msgs::msg::Range::INFRARED;
            message.field_of_view = 0.0;
            message.min_range = 0.0;
            message.max_range = 65.535;
            range_publisher_->publish(message);
        }

        rate.sleep();
    }
}

int HlLas1Range::get_range()
{
    std::lock_guard<std::mutex> lock(serial_mutex_);
    std::string error;
    return hl_las1_.read_range_mm(error);
}

void HlLas1Range::on_change_slave_id(
    const std::shared_ptr<picker_interfaces::srv::ChangeHlLas1SlaveId::Request> request,
    std::shared_ptr<picker_interfaces::srv::ChangeHlLas1SlaveId::Response> response)
{
    std::lock_guard<std::mutex> lock(serial_mutex_);

    std::string error;
    response->success = hl_las1_.change_slave_id(request->new_slave_id, error);
    if (!response->success)
    {
        response->message = error;
        return;
    }

    response->message = "设备地址修改成功，请同步修改 car_front_range_slave_id 并重新给传感器上电";
}

void HlLas1Range::on_change_baud_rate(
    const std::shared_ptr<picker_interfaces::srv::ChangeHlLas1BaudRate::Request> request,
    std::shared_ptr<picker_interfaces::srv::ChangeHlLas1BaudRate::Response> response)
{
    std::lock_guard<std::mutex> lock(serial_mutex_);

    std::string error;
    response->success = hl_las1_.change_baud_rate(request->baud_rate, error);
    if (!response->success)
    {
        response->message = error;
        return;
    }

    response->message = "设备波特率修改成功，请同步修改 car_front_range_serial_baud_rate 并重新给传感器上电";
}
