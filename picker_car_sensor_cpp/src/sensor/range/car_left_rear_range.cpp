#include "car_left_rear_range.hpp"
#include "../../picker_car_sensor_node.hpp"

#define LEFT_REAR_SERIAL_PORT "/dev/ttyCH9344USB15"
#define LEFT_REAR_SERIAL_BAUDRATE 115200 // 串口波特率

CarLeftRearRange::CarLeftRearRange(PickerCarSensorNode *pickerCarSensorNode) : pickerCarSensorNode_(pickerCarSensorNode),
                                                                               dypRange_(LEFT_REAR_SERIAL_PORT, LEFT_REAR_SERIAL_BAUDRATE)
{
    if (dypRange_.is_ready())
    {
        // 小车左后测距
        picker_car_left_rear_range_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::Range>("/picker_car/left_rear_range", 10);
        std::thread(std::bind(&CarLeftRearRange::publish_left_rear_range_thread, this)).detach();
    }
    else
    {
        printf("小车左后测距模块初始化失败\n");
    }
}

CarLeftRearRange::~CarLeftRearRange()
{
}

void CarLeftRearRange::publish_left_rear_range_thread()
{
    rclcpp::Rate rate(5); // 5Hz

    float field_of_view = 19 * M_PI / 180.0;

    while (rclcpp::ok())
    {
        float value = get_range();
        sensor_msgs::msg::Range msg_range;
        msg_range.range = value;
        msg_range.header.stamp = pickerCarSensorNode_->now();
        msg_range.header.frame_id = "car_left_rear_range_link";
        msg_range.radiation_type = sensor_msgs::msg::Range::ULTRASOUND;
        msg_range.field_of_view = field_of_view;
        msg_range.min_range = 20;
        msg_range.max_range = 4000;
        picker_car_left_rear_range_publisher_->publish(msg_range);

        rate.sleep();
    }
}

int CarLeftRearRange::get_range()
{
    while (is_busy_)
        ;
    is_busy_ = true;
    int value = dypRange_.read_range();
    is_busy_ = false;

    return value;
}