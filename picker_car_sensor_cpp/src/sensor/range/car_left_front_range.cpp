#include "car_left_front_range.hpp"
#include "../../picker_car_sensor_node.hpp"

#define LEFT_FRONT_SERIAL_PORT "/dev/ttyCH9344USB9"
#define LEFT_FRONT_SERIAL_BAUDRATE 115200 // 串口波特率

CarLeftFrontRange::CarLeftFrontRange(PickerCarSensorNode *pickerCarSensorNode) : pickerCarSensorNode_(pickerCarSensorNode),
                                                                           dypRange_(LEFT_FRONT_SERIAL_PORT, LEFT_FRONT_SERIAL_BAUDRATE)
{

    if (dypRange_.is_ready())
    {
        // 小车左前测距
        picker_car_left_front_range_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::Range>("/picker_car/left_front_range", 10);
        std::thread(std::bind(&CarLeftFrontRange::publish_left_front_range_thread, this)).detach();
    }
    else
    {
        printf("小车左前测距模块初始化失败\n");
    }
}

CarLeftFrontRange::~CarLeftFrontRange()
{
}



void CarLeftFrontRange::publish_left_front_range_thread()
{
    rclcpp::Rate rate(10); // 5Hz

    //float pre_value = 0;
    while (rclcpp::ok())
    {
        int value = get_range();
        if (value > 0)
        {
            sensor_msgs::msg::Range msg_range;
            msg_range.range = value / 1000.0;
            msg_range.header.stamp = pickerCarSensorNode_->now();
            msg_range.header.frame_id = "car_left_front_range_link";
            msg_range.radiation_type = sensor_msgs::msg::Range::ULTRASOUND;
            msg_range.field_of_view = 19 * M_PI / 180.0;
            msg_range.min_range = 0.02;
            msg_range.max_range = 4.0;
            picker_car_left_front_range_publisher_->publish(msg_range);

            //pre_value = value;
        }

        rate.sleep();
    }
}

int CarLeftFrontRange::get_range()
{
    while (is_busy_);
    is_busy_ = true;
    int value = dypRange_.read_range();
    is_busy_ = false;

    return value;
}