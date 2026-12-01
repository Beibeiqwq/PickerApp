#ifndef PICKER_STATUS_GATEWAY__STATUS_GATEWAY_NODE_HPP_
#define PICKER_STATUS_GATEWAY__STATUS_GATEWAY_NODE_HPP_

#include <atomic>
#include <condition_variable>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <action_msgs/msg/goal_status_array.hpp>
#include <picker_interfaces/diagnostic_state.hpp>
#include <nlohmann/json.hpp>
#include <rclcpp/rclcpp.hpp>
#include <rclcpp_action/rclcpp_action.hpp>
#include <sensor_msgs/msg/battery_state.hpp>

#include "picker_interfaces/action/road_net_navigate.hpp"
#include "picker_interfaces/msg/sj101_m_weight.hpp"

namespace picker_status_gateway
{

class StatusGatewayNode : public rclcpp::Node
{
public:
  explicit StatusGatewayNode(const rclcpp::NodeOptions & options = rclcpp::NodeOptions());
  ~StatusGatewayNode() override;

private:
  using DiagnosticStatus = diagnostic_msgs::msg::DiagnosticStatus;
  using DiagnosticMap = std::map<std::string, DiagnosticStatus>;
  using BatteryState = sensor_msgs::msg::BatteryState;
  using SJ101MWeight = picker_interfaces::msg::SJ101MWeight;
  using RoadNetNavigate = picker_interfaces::action::RoadNetNavigate;

  void loadParameters();
  void onDiagnostics(const diagnostic_msgs::msg::DiagnosticArray::SharedPtr msg);
  void onBatteryState(const BatteryState::SharedPtr msg);
  void onWeight(const SJ101MWeight::SharedPtr msg);
  void onRouteStatus(const action_msgs::msg::GoalStatusArray::SharedPtr msg);
  void onRouteFeedback(const RoadNetNavigate::Impl::FeedbackMessage::SharedPtr msg);
  void onReportTimer();
  nlohmann::json buildPayload();
  nlohmann::json buildDeviceJson(const std::string & name, const DiagnosticStatus * status) const;
  nlohmann::json buildDevicesJson(const DiagnosticMap & diagnostics) const;
  nlohmann::json buildBatteryJson(const DiagnosticMap & diagnostics) const;
  nlohmann::json buildArmJson(const DiagnosticMap & diagnostics) const;
  nlohmann::json buildArmGroupJson(
    const DiagnosticMap & diagnostics, const std::vector<std::string> & names) const;
  nlohmann::json buildArmFaultJson(const DiagnosticMap & diagnostics) const;
  nlohmann::json buildRouteJson() const;
  nlohmann::json buildWeightJson() const;
  std::string levelToString(uint8_t level) const;
  uint8_t worstLevel(uint8_t lhs, uint8_t rhs) const;
  nlohmann::json buildOverallJson(const DiagnosticMap & diagnostics) const;
  const DiagnosticStatus * findDiagnostic(
    const DiagnosticMap & diagnostics, const std::string & token) const;
  std::string diagnosticValue(const DiagnosticStatus & status, const std::string & key) const;
  std::string nowString() const;

  void enqueuePayload(std::string payload);
  void httpWorkerLoop();
  bool postJson(const std::string & payload, long * response_code, std::string * error_message) const;

  std::string backend_url_;
  std::string vehicle_id_;
  std::string auth_key_;
  std::string diagnostics_topic_;
  std::string route_action_name_;
  std::string route_status_topic_;
  std::string route_feedback_topic_;
  std::string battery_topic_;
  std::string weight_topic_;
  std::string weight_unit_;
  double rated_load_kg_{0.0};
  double weight_timeout_sec_{3.0};
  int report_period_ms_{1000};
  int http_timeout_ms_{800};

  rclcpp::Subscription<diagnostic_msgs::msg::DiagnosticArray>::SharedPtr diagnostics_sub_;
  rclcpp::Subscription<BatteryState>::SharedPtr battery_sub_;
  rclcpp::Subscription<SJ101MWeight>::SharedPtr weight_sub_;
  rclcpp::Subscription<action_msgs::msg::GoalStatusArray>::SharedPtr route_status_sub_;
  rclcpp::Subscription<RoadNetNavigate::Impl::FeedbackMessage>::SharedPtr route_feedback_sub_;
  rclcpp_action::Client<RoadNetNavigate>::SharedPtr route_action_client_;
  rclcpp::TimerBase::SharedPtr report_timer_;

  picker_diagnostics::Cache diagnostics_cache_;
  std::map<std::string, uint8_t> logged_levels_;
  double diagnostics_timeout_sec_{3.0};

  mutable std::mutex battery_mutex_;
  std::optional<float> latest_battery_percent_;

  struct WeightState
  {
    bool received{false};
    bool stable{false};
    bool overload{false};
    bool valid{false};
    double weight_kg{0.0};
    rclcpp::Time updated_at{0, 0, RCL_ROS_TIME};
    rclcpp::Time last_valid_at{0, 0, RCL_ROS_TIME};
  };

  mutable std::mutex weight_mutex_;
  WeightState weight_state_;

  struct RouteState
  {
    bool action_server_available{false};
    std::string state{"UNKNOWN"};
    std::string stage{"-"};
    std::string message{"-"};
    int last_node_id{0};
    int next_node_id{0};
    int current_edge_id{0};
    bool rerouted{false};
  };

  mutable std::mutex route_mutex_;
  RouteState route_state_;

  mutable std::mutex http_mutex_;
  std::condition_variable http_cv_;
  std::string pending_payload_;
  bool has_pending_payload_{false};
  bool stop_http_worker_{false};
  std::thread http_worker_;
};

}  // namespace picker_status_gateway

#endif  // PICKER_STATUS_GATEWAY__STATUS_GATEWAY_NODE_HPP_
