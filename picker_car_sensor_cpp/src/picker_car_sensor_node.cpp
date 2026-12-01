#include "picker_car_sensor_node.hpp"
#include "../../common/picker_command_define.h"
#include "../../common/config/pconfig.hpp"

#include <geometry_msgs/msg/transform_stamped.hpp>
#include <tf2/LinearMath/Quaternion.h>
#include <tf2_geometry_msgs/tf2_geometry_msgs.hpp>

PickerCarSensorNode::PickerCarSensorNode() : Node("picker_car_sensor_node"),
                                       //carFrontRange_(this),
                                       //carRearRange_(this),
                                       //carLeftFrontRange_(this),
                                       //carLeftRearRange_(this),
                                       hlLas1Range_(this),
                                       //carRightFrontRange_(this),
                                       //carRightRearRange_(this),
                                       gy95t_imu_(this),
                                       //jy901_imu_(this)
                                       //jy901_imu_serial_(this),
                                       h56Coulometer_(this), //电池 100%
                                       sj101m_(this), //     cpu占用高 100%
                                       rfidNode_(this)
                                       //infraredKnA009_(this)
                                       //yzUhfLeft_(this),
                                       //yzUhfRight_(this)
{
    publishImuStaticTransform();
    printParameters();
    // RCLCPP_INFO(this->get_logger(), "[Sensor]传感器节点初始化完成...");

    car_sensor_server_ = this->create_service<PickerCarSensorInterface>("/picker_car_sensor",
                                                                 std::bind(&PickerCarSensorNode::on_sensor_request, this, std::placeholders::_1, std::placeholders::_2));
    sj101m_command_server_ = this->create_service<SJ101MCommand>("/picker_car/sj101m_command",
                                                                 std::bind(&PickerCarSensorNode::on_sj101m_command_request, this, std::placeholders::_1, std::placeholders::_2));
}

PickerCarSensorNode::~PickerCarSensorNode()
{
}

void PickerCarSensorNode::publishImuStaticTransform()
{
    const auto pconfig = PConfig::get_pconfig();

    geometry_msgs::msg::TransformStamped transform;
    transform.header.stamp = this->now();
    transform.header.frame_id = "base_link";
    transform.child_frame_id = "imu_link";
    transform.transform.translation.x = pconfig->car_imu_x / 1000.0;
    transform.transform.translation.y = pconfig->car_imu_y / 1000.0;
    transform.transform.translation.z = pconfig->car_imu_z / 1000.0;

    tf2::Quaternion rotation;
    rotation.setRPY(
        pconfig->car_imu_roll_deg * M_PI / 180.0,
        pconfig->car_imu_pitch_deg * M_PI / 180.0,
        pconfig->car_imu_yaw_deg * M_PI / 180.0);
    rotation.normalize();
    transform.transform.rotation = tf2::toMsg(rotation);

    imu_static_tf_broadcaster_ =
        std::make_unique<tf2_ros::StaticTransformBroadcaster>(*this);
    imu_static_tf_broadcaster_->sendTransform(transform);
}

void PickerCarSensorNode::on_sensor_request(const std::shared_ptr<PickerCarSensorInterface::Request> request,
                                         std::shared_ptr<PickerCarSensorInterface::Response> response)
{
    RCLCPP_INFO(this->get_logger(), "收到传感器服务请求: %d，正在响应...", request->cmd);

    switch (request->cmd)
    {
        case PICKER_CAR_COMMAND_car_get_imu:
        {
            // if(gy95t_imu_.read_gy95t())
            // {
            //     response->result.push_back(gy95t_imu_.get_roll());
            //     response->result.push_back(gy95t_imu_.get_pitch());
            //     response->result.push_back(gy95t_imu_.get_yaw());
            //     response->result.push_back(gy95t_imu_.get_acc_x());
            //     response->result.push_back(gy95t_imu_.get_acc_y());
            //     response->result.push_back(gy95t_imu_.get_acc_z());
            //     response->result.push_back(gy95t_imu_.get_gyro_x());
            //     response->result.push_back(gy95t_imu_.get_gyro_y());
            //     response->result.push_back(gy95t_imu_.get_gyro_z());
            // }
            response->result.push_back(0);
            break;
        }
        // case PICKER_CAR_COMMAND_car_get_front_range:
        // {
        //     int value = carFrontRange_.get_range();
        //     response->result.push_back(value);
        //     break;
        // }
        // case PICKER_CAR_COMMAND_car_get_rear_range:
        // {
        //     int value = carRearRange_.get_range();
        //     response->result.push_back(value);
        //     break;
        // }
        // case PICKER_CAR_COMMAND_car_get_left_front_range:
        // {
        //     int value = carLeftFrontRange_.get_range();
        //     response->result.push_back(value);
        //     break;
        // }
        // case PICKER_CAR_COMMAND_car_get_left_rear_range:
        // {
        //     int value = carLeftRearRange_.get_range();
        //     response->result.push_back(value);
        //     break;
        // }
        // case PICKER_CAR_COMMAND_car_get_right_front_range:
        // {
        //     int value = carRightFrontRange_.get_range();
        //     response->result.push_back(value);
        //     break;
        // }
        // case PICKER_CAR_COMMAND_car_get_right_rear_range:
        // {
        //     int value = carRightRearRange_.get_range();
        //     response->result.push_back(value);
        //     break;
        // }
    }

    // RCLCPP_INFO(this->get_logger(), "响应传感器请求结束");
}

void PickerCarSensorNode::on_sj101m_command_request(const std::shared_ptr<SJ101MCommand::Request> request,
                                                    std::shared_ptr<SJ101MCommand::Response> response)
{
    RCLCPP_INFO(this->get_logger(), "收到SJ101M命令: %s", request->command.c_str());
    response->success = sj101m_.execute_command(request->command, request->args, response->response);
}

void PickerCarSensorNode::printParameters()
{
    PConfig::SharedPtr pconfig = PConfig::get_pconfig();

    RCLCPP_INFO(this->get_logger(), "*********************************************");
    RCLCPP_INFO(this->get_logger(), "*             传感器参数配置                *");
    RCLCPP_INFO(this->get_logger(), "*********************************************");
    RCLCPP_INFO(this->get_logger(), "* imu_serial:            %s", pconfig->car_imu_serial_name.c_str());
    RCLCPP_INFO(this->get_logger(), "* imu_baud_rate:         %d", pconfig->car_imu_serial_baud_rate);
    RCLCPP_INFO(this->get_logger(), "* imu_position:          %.3f %.3f %.3f m",
                pconfig->car_imu_x / 1000.0,
                pconfig->car_imu_y / 1000.0,
                pconfig->car_imu_z / 1000.0);
    RCLCPP_INFO(this->get_logger(), "* imu_mount_rpy:         %.2f %.2f %.2f deg",
                pconfig->car_imu_roll_deg,
                pconfig->car_imu_pitch_deg,
                pconfig->car_imu_yaw_deg);
    RCLCPP_INFO(this->get_logger(), "* imu_time_offset:       %.3f ms",
                pconfig->car_imu_time_offset_ms);
    RCLCPP_INFO(this->get_logger(), "* imu_gyro_z_bias:       %.6f rad/s",
                pconfig->car_imu_gyro_z_bias_rad_s);
    RCLCPP_INFO(this->get_logger(), "* imu_gyro_z_scale:      %.6f",
                pconfig->car_imu_gyro_z_scale);
    RCLCPP_INFO(this->get_logger(), "* imu_topic:             /picker_car/imu");
    RCLCPP_INFO(this->get_logger(), "* imu_frame_id:          imu_link");
    RCLCPP_INFO(this->get_logger(), "* rfid_serial:           %s", pconfig->car_rfid_serial_name.c_str());
    RCLCPP_INFO(this->get_logger(), "* rfid_baud_rate:        %d", pconfig->car_rfid_serial_baud_rate);
    RCLCPP_INFO(this->get_logger(), "* rfid_1_topic:          /picker_car/rfid_1");
    RCLCPP_INFO(this->get_logger(), "* rfid_2_topic:          /picker_car/rfid_2");
    RCLCPP_INFO(this->get_logger(), "* battery_serial:        %s", pconfig->car_battery_serial_name.c_str());
    RCLCPP_INFO(this->get_logger(), "* battery_baud_rate:     %d", pconfig->car_battery_serial_baud_rate);
    RCLCPP_INFO(this->get_logger(), "* battery_topic:         /picker_car/battery_state");
    RCLCPP_INFO(this->get_logger(), "* battery_frame_id:      battery_link");
    RCLCPP_INFO(this->get_logger(), "* weigh_serial:          %s", pconfig->car_weigh_serial_name.c_str());
    RCLCPP_INFO(this->get_logger(), "* weigh_baud_rate:       %d", pconfig->car_weigh_serial_baud_rate);
    RCLCPP_INFO(this->get_logger(), "* weigh_topic:           /picker_car/weigh");
    RCLCPP_INFO(this->get_logger(), "* sj101m_weight_topic:   /picker_car/sj101m_weight");
    RCLCPP_INFO(this->get_logger(), "* sj101m_log_topic:      /picker_car/sj101m_log");
    RCLCPP_INFO(this->get_logger(), "* sj101m_service:        /picker_car/sj101m_command");
    RCLCPP_INFO(this->get_logger(), "* hl_las1_serial:        %s", pconfig->car_H1las_range_serial_name.c_str());
    RCLCPP_INFO(this->get_logger(), "* hl_las1_baud_rate:     %d", pconfig->car_front_range_serial_baud_rate);
    RCLCPP_INFO(this->get_logger(), "* hl_las1_slave_id:      %d", pconfig->car_front_range_slave_id);
    RCLCPP_INFO(this->get_logger(), "* hl_las1_poll_rate_hz:  20.00");
    RCLCPP_INFO(this->get_logger(), "* hl_las1_topic:         /picker_car/front_range");
    RCLCPP_INFO(this->get_logger(), "* sensor_service:        /picker_car_sensor");
    RCLCPP_INFO(this->get_logger(), "*********************************************");
}
