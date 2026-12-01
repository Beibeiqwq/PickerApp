
#include "car_front_range.hpp"
#include "../../picker_car_sensor_node.hpp"

#define FRONT_SERIAL_PORT "/dev/ttyCH9344USB13"
#define FRONT_SERIAL_BAUDRATE 9600 // 串口波特率

CarFrontRange::CarFrontRange(PickerCarSensorNode *pickerCarSensorNode) : pickerCarSensorNode_(pickerCarSensorNode),
                                                                   dypRange_(FRONT_SERIAL_PORT, FRONT_SERIAL_BAUDRATE)
{

    if (dypRange_.is_ready())
    {
        // 小车前测距
        picker_car_front_range_publisher_ = pickerCarSensorNode->create_publisher<sensor_msgs::msg::Range>("/picker_car/front_range", 10);
        std::thread(std::bind(&CarFrontRange::publish_front_range_thread, this)).detach();
    }
    else
    {
        printf("小车前测距模块初始化失败\n");
    }

    // static_tf_broadcaster_ = std::make_shared<tf2_ros::StaticTransformBroadcaster>(pickerCarSensorNode_);

    // // 发布静态变换
    // geometry_msgs::msg::TransformStamped transform;
    // transform.header.stamp = pickerCarSensorNode_->now();
    // transform.header.frame_id = "base_link";
    // transform.child_frame_id = "car_front_range_link";
    // transform.transform.translation.x = 0.425; 
    // transform.transform.translation.y = 0.0;
    // transform.transform.translation.z = 0.259; 
    // transform.transform.rotation.w = 1.0;    // 无旋转

    // static_tf_broadcaster_->sendTransform(transform);
}

CarFrontRange::~CarFrontRange()
{
}

void CarFrontRange::publish_front_range_thread()
{
    rclcpp::Rate rate(10); // 5Hz

    //float pre_value = 0;
    while (rclcpp::ok())
    {
        float value = get_range();
        if (value > 0)
        {
            sensor_msgs::msg::Range msg_range;
            msg_range.range = value / 1000.0;
            msg_range.header.stamp = pickerCarSensorNode_->now();
            msg_range.header.frame_id = "car_front_range_link";
            msg_range.radiation_type = sensor_msgs::msg::Range::ULTRASOUND;
            msg_range.field_of_view = 60 * M_PI / 180.0;
            msg_range.min_range = 0.03;
            msg_range.max_range = 4.5;
            picker_car_front_range_publisher_->publish(msg_range);

            //pre_value = value;
        }

        rate.sleep();
    }
}

int CarFrontRange::get_range()
{
    while (is_busy_);
    is_busy_ = true;
    int value = dypRange_.read_range();
    is_busy_ = false;

    return value;
}