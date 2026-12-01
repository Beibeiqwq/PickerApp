#ifndef PICKER_STUDIO_DIAGNOSTICS__PICKER_DIAGNOSTICS_NODE_HPP_
#define PICKER_STUDIO_DIAGNOSTICS__PICKER_DIAGNOSTICS_NODE_HPP_

#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <diagnostic_updater/diagnostic_updater.hpp>
#include <nav_msgs/msg/occupancy_grid.hpp>
#include <rclcpp/rclcpp.hpp>




class PickerDiagnosticsNode : public rclcpp::Node
{
public:
  explicit PickerDiagnosticsNode(const rclcpp::NodeOptions & options = rclcpp::NodeOptions());

private:
  using Clock = std::chrono::steady_clock;

  void declareParameters();
  void onMap(const nav_msgs::msg::OccupancyGrid::SharedPtr msg);
  void checkMap(diagnostic_updater::DiagnosticStatusWrapper & status);
  void checkGraph(diagnostic_updater::DiagnosticStatusWrapper & status);
  void checkResources(diagnostic_updater::DiagnosticStatusWrapper & status);
  void summarize(
    const std::string & name, uint8_t level, const std::string & message);

  std::string map_topic_;
  std::string expected_map_frame_;
  std::vector<std::string> required_nodes_;
  std::vector<std::string> required_topics_;
  std::vector<std::string> required_actions_;
  double updater_period_sec_{1.0};
  double topic_timeout_sec_{3.0};
  double map_timeout_sec_{6.0};
  double max_unknown_ratio_{0.95};
  double error_unknown_ratio_{0.99};
  double cpu_warn_percent_{80.0};
  double cpu_error_percent_{95.0};
  double memory_warn_percent_{80.0};
  double memory_error_percent_{95.0};
  double disk_warn_percent_{80.0};
  double disk_error_percent_{95.0};

  diagnostic_updater::Updater diagnostics_;
  rclcpp::Subscription<nav_msgs::msg::OccupancyGrid>::SharedPtr map_sub_;
  rclcpp::Subscription<nav_msgs::msg::OccupancyGrid>::SharedPtr map_fallback_sub_;
  std::map<std::string, rclcpp::GenericSubscription::SharedPtr> topic_subs_;
  std::map<std::string, Clock::time_point> topic_received_;
  uint64_t previous_cpu_total_{0};
  uint64_t previous_cpu_idle_{0};

  mutable std::mutex mutex_;
  std::optional<nav_msgs::msg::OccupancyGrid> map_;
  Clock::time_point map_received_at_{};
  std::unordered_map<std::string, uint8_t> last_levels_;
};

#endif  // PICKER_STUDIO_DIAGNOSTICS__PICKER_DIAGNOSTICS_NODE_HPP_
