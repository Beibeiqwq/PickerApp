
#include "car_rear_range.hpp"
#include "../../picker_car_sensor_node.hpp"

#define REAR_SERIAL_PORT "/dev/ttyCH9344USB10"
#define REAR_SERIAL_BAUDRATE 9600 // 串口波特率

CarRearRange::CarRearRange(PickerCarSensorNode *pickerCarSensorNode) : pickerCarSensorNode_(pickerCarSensorNode),
                                                                 dypRange_(REAR_SERIAL_PORT, REAR_SERIAL_BAUDRATE)
{

    if (dypRange_.is_ready())
    {
        // 小车后测距
        picker_car_rear_range_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::Range>("/picker_car/rear_range", 10);
        std::thread(std::bind(&CarRearRange::publish_rear_range_thread, this)).detach();
    }
    else
    {
        printf("小车后测距模块初始化失败\n");
    }


}

CarRearRange::~CarRearRange()
{
}

void CarRearRange::publish_rear_range_thread()
{
    rclcpp::Rate rate(10); // 5Hz

    //float pre_value = 0;
    while (rclcpp::ok())
    {
        float value = dypRange_.read_range();
        if (value > 0)
        {
            sensor_msgs::msg::Range msg_range;
            msg_range.range = value/1000.0;
            msg_range.header.stamp = pickerCarSensorNode_->now();
            msg_range.header.frame_id = "car_rear_range_link";
            msg_range.radiation_type = sensor_msgs::msg::Range::ULTRASOUND;
            msg_range.field_of_view = 60 * M_PI / 180.0;
            msg_range.min_range = 0.03;
            msg_range.max_range = 4.5;
            picker_car_rear_range_publisher_->publish(msg_range);
           // pre_value = value;
        }

        rate.sleep();
    }
}

int CarRearRange::get_range()
{
    while (is_busy_);
    is_busy_ = true;
    int value = dypRange_.read_range();
    is_busy_ = false;

    return value;
}