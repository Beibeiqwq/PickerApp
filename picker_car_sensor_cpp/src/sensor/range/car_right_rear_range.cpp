#include "car_right_rear_range.hpp"
#include "../../picker_car_sensor_node.hpp"

#define RIGHT_REAR_SERIAL_PORT "/dev/ttyCH9344USB8"
#define RIGHT_REAR_SERIAL_BAUDRATE 115200 // 串口波特率

CarRightRearRange::CarRightRearRange(PickerCarSensorNode *pickerCarSensorNode) : pickerCarSensorNode_(pickerCarSensorNode),
                                                                           dypRange_(RIGHT_REAR_SERIAL_PORT, RIGHT_REAR_SERIAL_BAUDRATE)
{

    if (dypRange_.is_ready())
    {
        // 小车右后测距
        picker_car_right_rear_range_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::Range>("/picker_car/right_rear_range", 10);
        std::thread(std::bind(&CarRightRearRange::publish_right_rear_range_thread, this)).detach();
    }
    else
    {
        printf("小车右后测距模块初始化失败\n");
    }

}

CarRightRearRange::~CarRightRearRange()
{
}



void CarRightRearRange::publish_right_rear_range_thread()
{
    rclcpp::Rate rate(10); // 5Hz

    //int pre_value = 0;
    while (rclcpp::ok())
    {
        int value = dypRange_.read_range();
        if (value > 0)
        {
            sensor_msgs::msg::Range msg_range;
            msg_range.range = value/1000.0;
            msg_range.header.stamp = pickerCarSensorNode_->now();
            msg_range.header.frame_id = "car_right_rear_range_link";
            msg_range.radiation_type = sensor_msgs::msg::Range::ULTRASOUND;
            msg_range.field_of_view = 19 * M_PI / 180.0;
            msg_range.min_range = 0.02;
            msg_range.max_range = 4.0;
            picker_car_right_rear_range_publisher_->publish(msg_range);
            //pre_value = value;
        }

        rate.sleep();
    }
}

int CarRightRearRange::get_range()
{
    while (is_busy_);
    is_busy_ = true;
    int value = dypRange_.read_range();
    is_busy_ = false;

    return value;
}