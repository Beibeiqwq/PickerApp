#include "picker_web_console_node_internal.hpp"

namespace picker_studio::web_detail
{

namespace
{
std::string diagnosticLevelText(uint8_t level)
{
  switch (level) {
    case diagnostic_msgs::msg::DiagnosticStatus::OK: return "OK";
    case diagnostic_msgs::msg::DiagnosticStatus::WARN: return "WARN";
    case diagnostic_msgs::msg::DiagnosticStatus::ERROR: return "ERROR";
    case diagnostic_msgs::msg::DiagnosticStatus::STALE: return "STALE";
    default: return "UNKNOWN";
  }
}
}  // namespace

WebSnapshot PickerWebConsoleNode::snapshot()
{
  WebSnapshot result;
  Json system;
  {
    std::lock_guard<std::mutex> lock(system_mutex_);
    system = system_metrics_.json;
  }
  bool map_ready = false;
  std::optional<sensor_msgs::msg::LaserScan> scan;
  std::optional<nav_msgs::msg::Odometry> odom;
  std::optional<sensor_msgs::msg::BatteryState> battery;
  std::optional<nav_msgs::msg::Path> planned_path;
  std::optional<nav_msgs::msg::Path> follow_path;
  bool global_costmap_ready = false;
  bool local_costmap_ready = false;
  std::string stage;
  std::string route_message;
  std::string task_mode;
  bool task_running = false;
  bool task_stopping = false;
  bool bt_running = false;
  Json bt_status = Json{{"state", "IDLE"}, {"task_index", -1}, {"task_count", 0},
    {"waypoint", ""}, {"action", ""}, {"goal_id", 0}, {"stage", "IDLE"},
    {"progress", 0.0}, {"message", "等待任务"}};
  Json task_logs = Json::array();
  uint16_t next_node = 0;
  {
    std::lock_guard<std::mutex> lock(data_mutex_);
    map_ready = map_.has_value();
    scan = scan_;
    odom = odom_;
    battery = battery_;
    planned_path = planned_path_;
    follow_path = follow_path_;
    global_costmap_ready = global_costmap_.has_value();
    local_costmap_ready = local_costmap_.has_value();
    stage = route_stage_;
    route_message = route_message_;
    next_node = route_next_node_;
    if (bt_task_status_) {
      const auto & s = *bt_task_status_;
      static const char * states[] = {"IDLE", "RUNNING", "PAUSED", "STOPPING", "COMPLETED", "FAILED"};
      bt_status = {{"state", s.state < 6 ? states[s.state] : "UNKNOWN"},
        {"task_index", s.task_index}, {"task_count", s.task_count},
        {"waypoint", s.waypoint}, {"action", s.action}, {"goal_id", s.goal_id},
        {"stage", s.stage}, {"progress", s.progress}, {"message", s.message}};
    }
    result.map_revision = map_revision_;
    result.extra_revision = extra_revision_;
    result.map_frame = map_frame_cache_;
    result.route_map_frame = route_map_frame_cache_;
    result.route_map_revision = route_map_revision_;
  }
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    task_mode = task_mode_;
    task_running = task_pid_ > 0;
    task_stopping = task_stopping_;
    for (const auto & line : task_logs_) task_logs.push_back(line);
  }
  {
    std::lock_guard<std::mutex> lock(bt_task_mutex_);
    bt_running = bt_task_pid_ > 0;
  }
  const auto diagnostics = diagnostics_cache_.snapshot(diagnostics_timeout_sec_);
  Json devices = Json::array();
  for (const auto & name : {"scan", "imu", "encoder", "battery", "steering"}) {
    const auto status = picker_diagnostics::deviceStatus(diagnostics, name);
    Json age = nullptr;
    for (const auto & value : status.values) {
      if (value.key == "age_sec") {
        try { age = std::stod(value.value); } catch (const std::exception &) {}
      }
    }
    devices.push_back({{"name", name}, {"level", diagnosticLevelText(status.level)},
      {"age", age}, {"loss", nullptr}});
  }

  Json diagnostic_items = Json::array();
  Json diagnostic_counts = {{"ok", 0}, {"warn", 0}, {"error", 0}, {"stale", 0}};
  for (const auto & pair : diagnostics) {
    const auto & item = pair.second;
    const std::string count_key = item.level == diagnostic_msgs::msg::DiagnosticStatus::OK ? "ok" :
      item.level == diagnostic_msgs::msg::DiagnosticStatus::WARN ? "warn" :
      item.level == diagnostic_msgs::msg::DiagnosticStatus::ERROR ? "error" : "stale";
    diagnostic_counts[count_key] = diagnostic_counts[count_key].get<int>() + 1;
    Json values = Json::array();
    Json age = nullptr;
    for (const auto & value : item.values) {
      values.push_back({{"key", value.key}, {"value", value.value}});
      if (value.key == "source_age_sec") age = std::stod(value.value);
    }
    diagnostic_items.push_back({
      {"name", pair.first}, {"level", item.level}, {"level_text", diagnosticLevelText(item.level)},
      {"message", item.message}, {"hardware_id", item.hardware_id},
      {"age_sec", age}, {"values", values}});
  }
  const auto diagnostic_level = picker_diagnostics::worstLevel(diagnostics);
  Json diagnostics_json = {
    {"level", diagnosticLevelText(diagnostic_level)}, {"level_code", diagnostic_level},
    {"age_sec", nullptr}, {"counts", diagnostic_counts}, {"items", diagnostic_items}};
  Json pose = {{"valid", false}};
  try {
    const auto tf = tf_buffer_.lookupTransform("map", "base_link", tf2::TimePointZero);
      pose = {{"valid", true}, {"x", tf.transform.translation.x},
      {"y", tf.transform.translation.y}, {"yaw", yawFromQuaternion(tf.transform.rotation)}};
  } catch (const tf2::TransformException &) {
    if (odom) {
      pose = {{"valid", true}, {"x", odom->pose.pose.position.x},
        {"y", odom->pose.pose.position.y},
        {"yaw", yawFromQuaternion(odom->pose.pose.orientation)},
        {"frame", odom->header.frame_id.empty() ? "odom" : odom->header.frame_id},
        {"map_valid", false}};
    }
  }
  const auto publisher_count = [this](const std::string & topic) {
    return static_cast<int>(count_publishers(topic));
  };
  const bool map_tf_ready = [&]() {
    try {
      (void)tf_buffer_.lookupTransform("map", "base_link", tf2::TimePointZero);
      return true;
    } catch (const tf2::TransformException &) {
      return false;
    }
  }();
  result.state = {
    {"t", "state"}, {"map_revision", result.map_revision},
    {"map_ready", map_ready}, {"scan_ready", scan.has_value()},
    {"map_display_ready", !result.map_frame.empty()},
    {"route_map_ready", !result.route_map_frame.empty()},
    {"route_map_revision", result.route_map_revision},
    {"pose", pose},
    {"route_active", route_active_.load()}, {"route_stage", stage},
    {"route_message", route_message}, {"route_next_node", next_node},
    {"route_queue", routeQueueJson()},
    {"virtual_walls", virtualWallsJson()},
    {"virtual_wall_count", virtualWallsJson().size()},
    {"task_mode", task_mode}, {"task_running", task_running},
    {"task_stopping", task_stopping}, {"task_logs", task_logs},
    {"bt_task", bt_status}, {"bt_task_running", bt_running},
    {"selected_map_file", selectedMapFile()}, {"default_map_file", default_map_file_},
    {"localization_method", localization_method_},
    {"localization_methods", {"cartographer", "slam_toolbox", "amcl"}},
    {"auto_relocalize", auto_relocalize_},
    {"selected_slam_posegraph_file", selectedPosegraphFile()},
    {"planned_path", pathJson(planned_path)},
    {"follow_path", pathJson(follow_path)},
    {"global_costmap_ready", global_costmap_ready},
    {"local_costmap_ready", local_costmap_ready},
    {"map_save_service_ready", map_save_client_->service_is_ready()},
    {"map_serialize_service_ready", map_serialize_client_->service_is_ready()},
    {"manual_active", manual_active_.load()}, {"devices", devices},
    {"studio_control", studioControlStatus()},
    {"studio_vehicle", {{"name", studio_vehicle_name_}, {"sn", studio_vehicle_sn_}}},
    {"diagnostics", diagnostics_json},
    {"static_tf", staticTfSnapshot()},
    {"mapping_params", mappingParamsSnapshot()},
    {"system", system},
    {"battery", battery && std::isfinite(battery->percentage) ?
      Json(battery->percentage <= 1.0 ? battery->percentage * 100.0 : battery->percentage) :
      Json(nullptr)},
    {"voltage", battery && std::isfinite(battery->voltage) ?
      Json(battery->voltage) : Json(nullptr)},
    {"topics", {
      {"map", map_topic_}, {"map_publishers", publisher_count(map_topic_)},
      {"scan", scan_topic_}, {"scan_publishers", publisher_count(scan_topic_)},
      {"odom", odom_topic_}, {"odom_publishers", publisher_count(odom_topic_)},
      {"diagnostics", "/diagnostics"}, {"battery", battery_topic_},
      {"planned_path", planned_path_topic_}, {"follow_path", follow_path_topic_},
      {"global_costmap", global_costmap_topic_}, {"local_costmap", local_costmap_topic_},
      {"virtual_walls", virtual_wall_topic_},
      {"initial_pose", initial_pose_topic_},
      {"map_tf_ready", map_tf_ready},
      {"route_action_ready", route_client_->action_server_is_ready()}
    }},
    {"max_vx", max_vx_}, {"max_wz", max_wz_}
  };
  {
    std::lock_guard<std::mutex> lock(config_mutex_);
    result.state["task_config"] = task_config_cache_;
  }
  {
    std::lock_guard<std::mutex> lock(route_mutex_);
    result.state["route_nodes"] = route_nodes_;
    result.state["route_edges"] = route_edges_;
    result.state["route_file"] = routeFileForMap(selectedMapFile());
    result.state["route_file_exists"] = std::filesystem::is_regular_file(
      result.state["route_file"].get<std::string>());
    result.state["route_dirty"] = route_dirty_;
  }
  if (scan) {
    result.scan_frame = scanFrame(*scan,
      [this](const std::string & source_frame, const builtin_interfaces::msg::Time & stamp) {
        if (source_frame.empty()) return std::optional<std::array<double, 6>>{};
        try {
          const auto tf = tf_buffer_.lookupTransform(
            "map", source_frame, tf2_ros::fromMsg(stamp), tf2::durationFromSec(0.05));
          const auto & rotation = tf.transform.rotation;
          const tf2::Matrix3x3 matrix(
            tf2::Quaternion(rotation.x, rotation.y, rotation.z, rotation.w));
          return std::optional<std::array<double, 6>>({
            tf.transform.translation.x, tf.transform.translation.y,
            matrix[0][0], matrix[0][1], matrix[1][0], matrix[1][1]});
        } catch (const tf2::TransformException &) {
          return std::optional<std::array<double, 6>>{};
        }
      });
  }
  {
    std::lock_guard<std::mutex> lock(data_mutex_);
    if (!global_costmap_frame_cache_.empty()) {
      result.extra_frames.push_back(global_costmap_frame_cache_);
    }
    if (!local_costmap_frame_cache_.empty()) {
      result.extra_frames.push_back(local_costmap_frame_cache_);
    }
  }
  return result;
  }

}  // namespace picker_studio::web_detail
