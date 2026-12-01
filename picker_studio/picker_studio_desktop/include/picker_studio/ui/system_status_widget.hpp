#pragma once

#include <memory>
#include <string>
#include <unordered_map>

#include <QWidget>

#include <action_msgs/msg/goal_status_array.hpp>
#include <picker_interfaces/diagnostic_state.hpp>
#include <nav_msgs/msg/path.hpp>
#include <picker_interfaces/action/road_net_navigate.hpp>
#include <picker_interfaces/msg/drive_wheel_feedback.hpp>
#include <picker_interfaces/msg/sj101_m_weight.hpp>
#include <picker_interfaces/msg/steering_feedback.hpp>
#include <rclcpp/rclcpp.hpp>
#include <rclcpp_action/rclcpp_action.hpp>
#include <sensor_msgs/msg/battery_state.hpp>
#include <sensor_msgs/msg/imu.hpp>
#include <sensor_msgs/msg/range.hpp>
#include <std_msgs/msg/string.hpp>

#include "picker_studio/ui/ros_adapter.hpp"

class QLabel;
class QPlainTextEdit;
class QProcess;
class QPushButton;
class QTableWidget;
class QTimer;

namespace picker_studio
{

class SystemStatusWidget : public QWidget
{
public:
  explicit SystemStatusWidget(
    QWidget * parent = nullptr, std::shared_ptr<RosAdapter> ros_adapter = nullptr);
  ~SystemStatusWidget() override;

private:
  using RoadNetNavigate = picker_interfaces::action::RoadNetNavigate;

  void buildUi();
  void setupRos();
  void setupManagedProcess(
    QProcess * process, const QString & name, QLabel * status_label,
    QPushButton * start_button, QPushButton * stop_button);
  void startCar();
  void stopCar();
  void startArm();
  void stopArm();
  void stopManagedProcess(QProcess * process, const QString & name);
  void updateProcessControls();
  void appendLog(const QString & message);
  void updateTelemetryRow(
    const std::string & name, const QString & state, const QString & value);
  void refreshDiagnostics();
  void refreshNodeSummary();
  void updatePathRow(int row, const nav_msgs::msg::Path & path);
  static QString healthLevelText(uint8_t level);

  QLabel * overall_label_{nullptr};
  QLabel * node_summary_label_{nullptr};
  QTableWidget * health_table_{nullptr};
  QTableWidget * telemetry_table_{nullptr};
  std::unordered_map<std::string, int> telemetry_rows_;

  QLabel * arm_state_label_{nullptr};
  QLabel * arm_diagnostics_label_{nullptr};
  QLabel * arm_normal_label_{nullptr};
  QLabel * arm_faulty_label_{nullptr};
  QLabel * arm_name_label_{nullptr};
  QLabel * arm_fault_bits_label_{nullptr};
  QTableWidget * arm_detail_table_{nullptr};

  QLabel * route_server_label_{nullptr};
  QLabel * route_state_label_{nullptr};
  QLabel * route_stage_label_{nullptr};
  QLabel * route_message_label_{nullptr};
  QLabel * route_nodes_label_{nullptr};
  QLabel * route_edge_label_{nullptr};
  QLabel * route_rerouted_label_{nullptr};
  QLabel * route_legacy_label_{nullptr};
  QLabel * route_update_label_{nullptr};
  QTableWidget * path_table_{nullptr};

  QProcess * car_process_{nullptr};
  QProcess * arm_process_{nullptr};
  QPushButton * car_start_button_{nullptr};
  QPushButton * car_stop_button_{nullptr};
  QPushButton * arm_start_button_{nullptr};
  QPushButton * arm_stop_button_{nullptr};
  QLabel * car_process_label_{nullptr};
  QLabel * arm_process_label_{nullptr};
  QPlainTextEdit * log_text_{nullptr};
  bool car_nodes_detected_{false};
  bool arm_node_detected_{false};
  bool car_restart_allowed_{false};
  bool arm_restart_allowed_{false};

  QTimer * refresh_timer_{nullptr};
  rclcpp::Node::SharedPtr node_;
  std::shared_ptr<RosAdapter> ros_adapter_;
  picker_diagnostics::Cache diagnostics_cache_;
  rclcpp::Subscription<diagnostic_msgs::msg::DiagnosticArray>::SharedPtr diagnostics_sub_;
  rclcpp::Subscription<picker_interfaces::msg::DriveWheelFeedback>::SharedPtr wheel_sub_;
  rclcpp::Subscription<picker_interfaces::msg::SteeringFeedback>::SharedPtr steering_sub_;
  rclcpp::Subscription<sensor_msgs::msg::BatteryState>::SharedPtr battery_sub_;
  rclcpp::Subscription<sensor_msgs::msg::Range>::SharedPtr range_sub_;
  rclcpp::Subscription<sensor_msgs::msg::Imu>::SharedPtr imu_sub_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr rfid_1_sub_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr rfid_2_sub_;
  rclcpp::Subscription<picker_interfaces::msg::SJ101MWeight>::SharedPtr weight_sub_;
  rclcpp::Subscription<action_msgs::msg::GoalStatusArray>::SharedPtr route_status_sub_;
  rclcpp::Subscription<RoadNetNavigate::Impl::FeedbackMessage>::SharedPtr route_feedback_sub_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr legacy_status_sub_;
  rclcpp::Subscription<nav_msgs::msg::Path>::SharedPtr planned_path_sub_;
  rclcpp::Subscription<nav_msgs::msg::Path>::SharedPtr follow_path_sub_;
  rclcpp::Subscription<nav_msgs::msg::Path>::SharedPtr reroute_path_sub_;
  rclcpp_action::Client<RoadNetNavigate>::SharedPtr route_client_;
};

}  // namespace picker_studio
