#include "picker_studio/diagnostics/picker_diagnostics_node.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <string>
#include <sys/statvfs.h>
#include <sstream>
#include <set>

using namespace std::chrono_literals;

namespace
{
constexpr const char * kHardwareId = "picker_robot";

double clampPercent(double value)
{
  return std::max(0.0, std::min(100.0, value));
}
}  // namespace

PickerDiagnosticsNode::PickerDiagnosticsNode(const rclcpp::NodeOptions & options)
: Node("picker_diagnostics", options), diagnostics_(this)
{
  declareParameters();
  diagnostics_.setHardwareID(kHardwareId);
  diagnostics_.setPeriod(updater_period_sec_);
  diagnostics_.add("system/map", this, &PickerDiagnosticsNode::checkMap);
  diagnostics_.add("system/graph", this, &PickerDiagnosticsNode::checkGraph);
  diagnostics_.add("system/resources", this, &PickerDiagnosticsNode::checkResources);

  map_sub_ = create_subscription<nav_msgs::msg::OccupancyGrid>(
    map_topic_, rclcpp::QoS(1).reliable().transient_local(),
    std::bind(&PickerDiagnosticsNode::onMap, this, std::placeholders::_1));
  map_fallback_sub_ = create_subscription<nav_msgs::msg::OccupancyGrid>(
    map_topic_, rclcpp::QoS(1).best_effort(),
    std::bind(&PickerDiagnosticsNode::onMap, this, std::placeholders::_1));

  RCLCPP_INFO(get_logger(), "diagnostics node started; publishing /diagnostics");
}

void PickerDiagnosticsNode::declareParameters()
{
  const auto positive = [](double value, double fallback) {
      return value > 0.0 ? value : fallback;
    };
  updater_period_sec_ = positive(
    declare_parameter<double>("diagnostics.updater_period_sec", 1.0), 1.0);
  topic_timeout_sec_ = positive(
    declare_parameter<double>("diagnostics.topic_timeout_sec", 3.0), 3.0);
  map_timeout_sec_ = positive(
    declare_parameter<double>("diagnostics.map_timeout_sec", 6.0), 6.0);
  max_unknown_ratio_ = std::clamp(
    declare_parameter<double>("diagnostics.max_unknown_ratio", 0.95), 0.0, 1.0);
  error_unknown_ratio_ = std::clamp(
    declare_parameter<double>("diagnostics.error_unknown_ratio", 0.99), max_unknown_ratio_, 1.0);
  cpu_warn_percent_ = declare_parameter<double>("diagnostics.cpu_warn_percent", 80.0);
  cpu_error_percent_ = declare_parameter<double>("diagnostics.cpu_error_percent", 95.0);
  memory_warn_percent_ = declare_parameter<double>("diagnostics.memory_warn_percent", 80.0);
  memory_error_percent_ = declare_parameter<double>("diagnostics.memory_error_percent", 95.0);
  disk_warn_percent_ = declare_parameter<double>("diagnostics.disk_warn_percent", 80.0);
  disk_error_percent_ = declare_parameter<double>("diagnostics.disk_error_percent", 95.0);
  map_topic_ = declare_parameter<std::string>("topics.map", "/map");
  expected_map_frame_ = declare_parameter<std::string>("diagnostics.expected_map_frame", "map");
  required_nodes_ = declare_parameter<std::vector<std::string>>(
    "diagnostics.required_nodes", std::vector<std::string>{});
  required_topics_ = declare_parameter<std::vector<std::string>>(
    "diagnostics.required_topics", std::vector<std::string>{"/map", "/picker_car/odom"});
  required_actions_ = declare_parameter<std::vector<std::string>>(
    "diagnostics.required_actions", std::vector<std::string>{"road_net_navigate"});
}

void PickerDiagnosticsNode::onMap(const nav_msgs::msg::OccupancyGrid::SharedPtr msg)
{
  if (!msg) return;
  std::lock_guard<std::mutex> lock(mutex_);
  map_ = *msg;
  map_received_at_ = Clock::now();
}

void PickerDiagnosticsNode::summarize(
  const std::string & name, uint8_t level, const std::string & message)
{
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = last_levels_.find(name);
  const bool changed = it == last_levels_.end() || it->second != level;
  if (changed) {
    if (level == diagnostic_msgs::msg::DiagnosticStatus::ERROR) {
      RCLCPP_ERROR(get_logger(), "%s: %s", name.c_str(), message.c_str());
    } else if (level == diagnostic_msgs::msg::DiagnosticStatus::WARN ||
      level == diagnostic_msgs::msg::DiagnosticStatus::STALE)
    {
      RCLCPP_WARN(get_logger(), "%s: %s", name.c_str(), message.c_str());
    } else {
      RCLCPP_INFO(get_logger(), "%s recovered: %s", name.c_str(), message.c_str());
    }
    last_levels_[name] = level;
  }
}

void PickerDiagnosticsNode::checkMap(diagnostic_updater::DiagnosticStatusWrapper & status)
{
  std::optional<nav_msgs::msg::OccupancyGrid> map;
  Clock::time_point received_at;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    map = map_;
    received_at = map_received_at_;
  }

  if (!map) {
    status.summary(diagnostic_msgs::msg::DiagnosticStatus::STALE, "等待地图");
    summarize("system/map", diagnostic_msgs::msg::DiagnosticStatus::STALE, "等待地图");
    return;
  }

  const double age = std::chrono::duration<double>(Clock::now() - received_at).count();
  status.add("age_sec", age);
  status.add("frame_id", map->header.frame_id);
  status.add("resolution", map->info.resolution);
  status.add("width", static_cast<int64_t>(map->info.width));
  status.add("height", static_cast<int64_t>(map->info.height));

  if (age > map_timeout_sec_) {
    status.summary(diagnostic_msgs::msg::DiagnosticStatus::STALE, "地图消息超时");
    summarize("system/map", diagnostic_msgs::msg::DiagnosticStatus::STALE, "地图消息超时");
    return;
  }
  if (map->header.frame_id != expected_map_frame_) {
    status.summary(diagnostic_msgs::msg::DiagnosticStatus::ERROR, "地图坐标系错误");
    summarize("system/map", diagnostic_msgs::msg::DiagnosticStatus::ERROR, "地图坐标系错误");
    return;
  }
  if (!std::isfinite(map->info.resolution) || map->info.resolution <= 0.0f ||
    map->info.width == 0 || map->info.height == 0 ||
    map->info.width * static_cast<size_t>(map->info.height) != map->data.size())
  {
    status.summary(diagnostic_msgs::msg::DiagnosticStatus::ERROR, "地图尺寸或分辨率无效");
    summarize("system/map", diagnostic_msgs::msg::DiagnosticStatus::ERROR, "地图尺寸或分辨率无效");
    return;
  }

  size_t unknown = 0;
  for (const auto value : map->data) {
    if (value == -1) {
      ++unknown;
    } else if (value < 0 || value > 100) {
      status.summary(diagnostic_msgs::msg::DiagnosticStatus::ERROR, "地图栅格值越界");
      summarize("system/map", diagnostic_msgs::msg::DiagnosticStatus::ERROR, "地图栅格值越界");
      return;
    }
  }

  const double unknown_ratio = static_cast<double>(unknown) / map->data.size();
  status.add("unknown_ratio", unknown_ratio);
  RCLCPP_DEBUG(get_logger(), "map age=%.3fs unknown_ratio=%.4f", age, unknown_ratio);
  uint8_t level = diagnostic_msgs::msg::DiagnosticStatus::OK;
  std::string message = "地图完整";
  if (unknown_ratio > error_unknown_ratio_) {
    level = diagnostic_msgs::msg::DiagnosticStatus::ERROR;
    message = "地图未知区域过多";
  } else if (unknown_ratio > max_unknown_ratio_) {
    level = diagnostic_msgs::msg::DiagnosticStatus::WARN;
    message = "地图未知区域偏多";
  }
  status.summary(level, message);
  summarize("system/map", level, message);
}

void PickerDiagnosticsNode::checkGraph(diagnostic_updater::DiagnosticStatusWrapper & status)
{
  const auto nodes = get_node_names();
  const auto topics = get_topic_names_and_types();
  // 全局服务列表也包含客户端端点，必须按节点查询实际服务端。
  std::set<std::string> services;
  if (!required_actions_.empty()) {
    for (const auto & node : get_node_graph_interface()->get_node_names_and_namespaces()) {
      for (const auto & service : get_service_names_and_types_by_node(node.first, node.second)) {
        services.insert(service.first);
      }
    }
  }
  std::vector<std::string> missing;
  const auto absolute = [](const std::string & name) {
      return name.empty() || name.front() == '/' ? name : "/" + name;
    };
  for (const auto & node : required_nodes_) {
    if (std::find(nodes.begin(), nodes.end(), absolute(node)) == nodes.end()) {
      missing.push_back("node:" + node);
    }
  }
  for (const auto & configured_topic : required_topics_) {
    const auto topic = absolute(configured_topic);
    const auto found = topics.find(topic);
    if (found == topics.end() || count_publishers(topic) == 0) {
      missing.push_back("publisher:" + topic);
      continue;
    }
    // 地图由专用诊断校验；其余必需主题只验证 ROS 消息链路，不重复驱动检查。
    if (topic == map_topic_) continue;
    if (!topic_subs_.count(topic) && !found->second.empty()) {
      topic_subs_[topic] = create_generic_subscription(
        topic, found->second.front(), rclcpp::QoS(1).best_effort(),
        [this, topic](std::shared_ptr<rclcpp::SerializedMessage>) {
          topic_received_[topic] = Clock::now();
        });
    }
    const auto received = topic_received_.find(topic);
    if (received == topic_received_.end() ||
      std::chrono::duration<double>(Clock::now() - received->second).count() > topic_timeout_sec_)
    {
      missing.push_back("data:" + topic);
    }
  }
  for (const auto & action : required_actions_) {
    const auto prefix = absolute(action) + "/_action/";
    if (!services.count(prefix + "send_goal") || !services.count(prefix + "get_result") ||
      !services.count(prefix + "cancel_goal"))
    {
      missing.push_back("action:" + action);
    }
  }
  std::string details;
  for (const auto & item : missing) {
    if (!details.empty()) details += ", ";
    details += item;
  }
  status.add("missing_count", static_cast<int64_t>(missing.size()));
  status.add("missing", details);
  const auto level = missing.empty() ? diagnostic_msgs::msg::DiagnosticStatus::OK :
    diagnostic_msgs::msg::DiagnosticStatus::ERROR;
  const auto message = missing.empty() ? std::string("ROS 图正常") : "ROS 通信不可用: " + details;
  status.summary(level, message);
  summarize("system/graph", level, message);
}

void PickerDiagnosticsNode::checkResources(diagnostic_updater::DiagnosticStatusWrapper & status)
{
  bool available = true;
  double cpu = 0.0;
  {
    std::ifstream file("/proc/stat");
    std::string line;
    std::getline(file, line);
    std::istringstream fields(line);
    std::string label;
    uint64_t user = 0, nice = 0, system = 0, idle = 0, iowait = 0;
    uint64_t irq = 0, softirq = 0, steal = 0;
    if (fields >> label >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal) {
      const uint64_t total = user + nice + system + idle + iowait + irq + softirq + steal;
      const uint64_t idle_total = idle + iowait;
      if (previous_cpu_total_ && total > previous_cpu_total_) {
        cpu = clampPercent(100.0 * (1.0 - static_cast<double>(idle_total - previous_cpu_idle_) /
          static_cast<double>(total - previous_cpu_total_)));
      } else {
        available = false;
      }
      previous_cpu_total_ = total;
      previous_cpu_idle_ = idle_total;
    } else available = false;
  }
  double memory = 0.0;
  {
    std::ifstream file("/proc/meminfo");
    std::string line;
    double total = 0.0, free = -1.0;
    while (std::getline(file, line)) {
      std::istringstream fields(line);
      std::string key;
      double value = 0.0;
      if (!(fields >> key >> value)) continue;
      if (key == "MemTotal:") total = value;
      if (key == "MemAvailable:") free = value;
    }
    if (total > 0.0 && free >= 0.0) memory = clampPercent(100.0 * (total - free) / total);
    else available = false;
  }
  double disk = 0.0;
  struct statvfs stat{};
  if (statvfs("/", &stat) == 0 && stat.f_blocks > 0) {
    disk = clampPercent(100.0 * static_cast<double>(stat.f_blocks - stat.f_bavail) /
      static_cast<double>(stat.f_blocks));
  } else available = false;
  if (!available) {
    status.summary(diagnostic_msgs::msg::DiagnosticStatus::STALE, "等待系统资源采样");
    summarize("system/resources", diagnostic_msgs::msg::DiagnosticStatus::STALE, "等待系统资源采样");
    return;
  }
  RCLCPP_DEBUG(get_logger(), "resources cpu=%.1f%% memory=%.1f%% disk=%.1f%%", cpu, memory, disk);
  status.add("cpu_percent", cpu);
  status.add("memory_percent", memory);
  status.add("disk_percent", disk);

  uint8_t level = diagnostic_msgs::msg::DiagnosticStatus::OK;
  std::string message = "系统资源正常";
  if (cpu >= cpu_error_percent_ || memory >= memory_error_percent_ || disk >= disk_error_percent_) {
    level = diagnostic_msgs::msg::DiagnosticStatus::ERROR;
    message = "系统资源使用率过高";
  } else if (cpu >= cpu_warn_percent_ || memory >= memory_warn_percent_ || disk >= disk_warn_percent_) {
    level = diagnostic_msgs::msg::DiagnosticStatus::WARN;
    message = "系统资源使用率偏高";
  }
  status.summary(level, message);
  summarize("system/resources", level, message);
}
