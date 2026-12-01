#include "car_right_front_range.hpp"
#include "../../picker_car_sensor_node.hpp"

#define RIGHT_FRONT_SERIAL_PORT "/dev/ttyCH9344USB12"
#define RIGHT_FRONT_SERIAL_BAUDRATE 115200 // 串口波特率

CarRightFrontRange::CarRightFrontRange(PickerCarSensorNode *pickerCarSensorNode) : pickerCarSensorNode_(pickerCarSensorNode),
                                                                             dypRange_(RIGHT_FRONT_SERIAL_PORT, RIGHT_FRONT_SERIAL_BAUDRATE)
{
    
    if (dypRange_.is_ready())
    {
        // 小车右前测距
        picker_car_right_front_range_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::Range>("/picker_car/right_front_range", 10);
        std::thread(std::bind(&CarRightFrontRange::publish_right_front_range_thread, this)).detach();
        
    }
    else
    {
        printf("小车右前测距模块初始化失败\n");
    }
        //static_tf_broadcaster_ = std::make_shared<tf2_ros::StaticTransformBroadcaster>(pickerCarSensorNode_);
}


CarRightFrontRange::~CarRightFrontRange()
{
}




void CarRightFrontRange::publish_right_front_range_thread()
{
    rclcpp::Rate rate(10); // 5Hz

    //int pre_value = 0;
    while (rclcpp::ok())
    {
        int value = get_range();
        if (value > 0)
        {
            sensor_msgs::msg::Range msg_range;
            msg_range.range = value/1000.0;
            msg_range.header.stamp = pickerCarSensorNode_->now();
            msg_range.header.frame_id = "car_right_front_range_link";
            msg_range.radiation_type = sensor_msgs::msg::Range::ULTRASOUND;
            msg_range.field_of_view = 19 * M_PI / 180.0;
            msg_range.min_range = 0.02;
            msg_range.max_range = 4.0;
            picker_car_right_front_range_publisher_->publish(msg_range);

            //pre_value = value;
        }

        rate.sleep();
    }
}

int CarRightFrontRange::get_range()
{
    while (is_busy_);
    is_busy_ = true;
    int value = dypRange_.read_range();
    is_busy_ = false;

    return value;
}