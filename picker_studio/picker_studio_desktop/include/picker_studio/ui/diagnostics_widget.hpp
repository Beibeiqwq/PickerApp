#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

#include <QStringList>
#include <QWidget>

#include <action_msgs/msg/goal_status_array.hpp>
#include <geometry_msgs/msg/quaternion.hpp>
#include <picker_interfaces/action/picker_arm_move.hpp>
#include <picker_interfaces/msg/drive_wheel_feedback.hpp>
#include <picker_interfaces/msg/sj101_m_weight.hpp>
#include <picker_interfaces/diagnostic_state.hpp>
#include <picker_interfaces/srv/sj101_m_command.hpp>
#include <rclcpp/rclcpp.hpp>
#include <rclcpp_action/rclcpp_action.hpp>
#include <rcl_interfaces/msg/parameter_type.hpp>
#include <rcl_interfaces/srv/get_parameters.hpp>
#include <sensor_msgs/msg/imu.hpp>
#include <sensor_msgs/msg/range.hpp>
#include <sensor_msgs/msg/battery_state.hpp>
#include <std_msgs/msg/float32.hpp>
#include <std_msgs/msg/float64_multi_array.hpp>
#include <std_msgs/msg/string.hpp>
#include <std_srvs/srv/trigger.hpp>
#include <tf2_ros/buffer.h>
#include <tf2_ros/transform_listener.h>

#include "picker_studio/ui/ros_adapter.hpp"

class QComboBox;
class QLabel;
class QLineEdit;
class QSlider;
class QTextEdit;

namespace picker_studio
{

class DiagnosticsWidget : public QWidget
{
public:
  enum class Page { Device, Imu, Weighing };
  explicit DiagnosticsWidget(
    QWidget * parent = nullptr, Page page = Page::Device,
    std::shared_ptr<RosAdapter> ros_adapter = nullptr);
  ~DiagnosticsWidget() override;

private:
  using PickerArmMove = picker_interfaces::action::PickerArmMove;
  using ArmGoalHandle = rclcpp_action::ClientGoalHandle<PickerArmMove>;

  void buildUi();
  void setupRos();
  void alignImuToMap();
  bool saveImuYawOffset(double offset, QString & error) const;
  bool lookupCurrentMapYaw(double & yaw, QString & error) const;
  void sendWeighCommand();
  void sendWheelCommand(double left_speed, double right_speed);
  void sendSteeringCommand(int command, double p1 = 0.0, double p2 = 0.0, double p3 = 0.0);
  void sendWeighRequest(const QString & command, const QStringList & args = {}, bool confirm = false);
  void appendWeighLog(const QString & text);
  void appendCalibrationFeedback(const QString & text);
  QString currentValue(const QComboBox * combo) const;
  void sendArmMove(int command, const QString & name);
  void dispatchArmMove(int command, const QString & name);
  void setStatus(const QString & text);
  static bool actionIsActive(const action_msgs::msg::GoalStatusArray & status);

  QLabel * imu_value_label_{nullptr};
  QLabel * imu_alignment_value_label_{nullptr};
  QLabel * weight_connection_label_{nullptr};
  QLabel * weight_label_{nullptr};
  QLabel * weight_stable_label_{nullptr};
  QLabel * weight_overload_label_{nullptr};
  QLabel * weight_mode_label_{nullptr};
  QLabel * weight_raw_label_{nullptr};
  QLabel * cal_status_label_{nullptr};
  QLabel * chassis_state_label_{nullptr};
  QLabel * arm_state_label_{nullptr};
  QLabel * status_label_{nullptr};
  QLabel * steering_cmd_label_{nullptr};
  QLabel * steering_feedback_label_{nullptr};
  QLabel * steering_info_label_{nullptr};
  QLabel * wheel_feedback_label_{nullptr};
  QLabel * front_range_label_{nullptr};
  QLabel * rear_range_label_{nullptr};
  QLabel * left_front_range_label_{nullptr};
  QLabel * left_rear_range_label_{nullptr};
  QLabel * right_front_range_label_{nullptr};
  QLabel * right_rear_range_label_{nullptr};
  QLabel * car_imu_label_{nullptr};
  QLabel * car_weigh_label_{nullptr};
  QLabel * left_rfid_label_{nullptr};
  QLabel * right_rfid_label_{nullptr};
  QLineEdit * left_wheel_speed_edit_{nullptr};
  QLineEdit * right_wheel_speed_edit_{nullptr};
  QSlider * left_wheel_speed_slider_{nullptr};
  QSlider * right_wheel_speed_slider_{nullptr};
  QLineEdit * steering_angle_edit_{nullptr};
  QLineEdit * steering_speed_edit_{nullptr};
  QLineEdit * steering_p_edit_{nullptr};
  QLineEdit * steering_i_edit_{nullptr};
  QLineEdit * steering_d_edit_{nullptr};
  QTextEdit * wheel_status_text_{nullptr};
  QTextEdit * battery_status_text_{nullptr};
  QComboBox * weigh_command_combo_{nullptr};
  QLineEdit * weigh_args_edit_{nullptr};
  QLineEdit * recovery_params_file_edit_{nullptr};
  QComboBox * filter_combo_{nullptr};
  QComboBox * openc_combo_{nullptr};
  QComboBox * speed_combo_{nullptr};
  QComboBox * times_combo_{nullptr};
  QComboBox * printx_combo_{nullptr};
  QComboBox * cal_x1_combo_{nullptr};
  QComboBox * cal_x2_combo_{nullptr};
  QLineEdit * cal_full_scale_edit_{nullptr};
  QLineEdit * cal_weight_edit_{nullptr};
  QTextEdit * weigh_log_text_{nullptr};
  QTextEdit * cal_feedback_text_{nullptr};

  rclcpp::Node::SharedPtr node_;
  std::shared_ptr<RosAdapter> ros_adapter_;
  std::unique_ptr<tf2_ros::Buffer> tf_buffer_;
  std::unique_ptr<tf2_ros::TransformListener> tf_listener_;
  rclcpp::Subscription<sensor_msgs::msg::Imu>::SharedPtr imu_sub_;
  rclcpp::Publisher<std_msgs::msg::Float64MultiArray>::SharedPtr wheel_cmd_pub_;
  rclcpp::Publisher<std_msgs::msg::Float64MultiArray>::SharedPtr steering_cmd_pub_;
  rclcpp::Subscription<std_msgs::msg::Float64MultiArray>::SharedPtr wheel_feedback_sub_;
  rclcpp::Subscription<std_msgs::msg::Float64MultiArray>::SharedPtr steering_feedback_sub_;
  rclcpp::Subscription<sensor_msgs::msg::Range>::SharedPtr front_range_sub_;
  rclcpp::Subscription<sensor_msgs::msg::Range>::SharedPtr rear_range_sub_;
  rclcpp::Subscription<sensor_msgs::msg::Range>::SharedPtr left_front_range_sub_;
  rclcpp::Subscription<sensor_msgs::msg::Range>::SharedPtr left_rear_range_sub_;
  rclcpp::Subscription<sensor_msgs::msg::Range>::SharedPtr right_front_range_sub_;
  rclcpp::Subscription<sensor_msgs::msg::Range>::SharedPtr right_rear_range_sub_;
  rclcpp::Subscription<std_msgs::msg::Float32>::SharedPtr car_weigh_sub_;
  rclcpp::Subscription<sensor_msgs::msg::BatteryState>::SharedPtr battery_sub_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr left_rfid_sub_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr right_rfid_sub_;
  rclcpp::Subscription<picker_interfaces::msg::SJ101MWeight>::SharedPtr weight_sub_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr weigh_log_sub_;
  rclcpp::Subscription<picker_interfaces::msg::DriveWheelFeedback>::SharedPtr wheel_sub_;
  rclcpp::Subscription<action_msgs::msg::GoalStatusArray>::SharedPtr route_status_sub_;
  rclcpp::Subscription<action_msgs::msg::GoalStatusArray>::SharedPtr arm_move_status_sub_;
  rclcpp::Subscription<action_msgs::msg::GoalStatusArray>::SharedPtr arm_grab_status_sub_;
  rclcpp::Client<std_srvs::srv::Trigger>::SharedPtr align_imu_client_;
  rclcpp::Client<rcl_interfaces::srv::GetParameters>::SharedPtr get_imu_offset_client_;
  rclcpp::Client<picker_interfaces::srv::SJ101MCommand>::SharedPtr weigh_client_;
  picker_diagnostics::Cache diagnostics_cache_;
  rclcpp::Subscription<diagnostic_msgs::msg::DiagnosticArray>::SharedPtr diagnostics_sub_;
  rclcpp_action::Client<PickerArmMove>::SharedPtr arm_move_client_;
  std::atomic_int stationary_samples_{0};
  std::atomic<double> latest_imu_yaw_{0.0};
  std::atomic<int64_t> latest_imu_time_ns_{0};
  std::atomic_bool latest_imu_valid_{false};
  std::atomic_bool route_active_{false};
  std::atomic_bool arm_move_active_{false};
  std::atomic_bool arm_grab_active_{false};
  Page page_{Page::Device};
};

}  // namespace picker_studio
