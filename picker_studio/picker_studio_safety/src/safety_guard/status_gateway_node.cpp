#include "picker_studio/status_gateway/status_gateway_node.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <sstream>

#include <action_msgs/msg/goal_status.hpp>
#include <curl/curl.h>

namespace picker_status_gateway
{
namespace
{
const std::vector<std::string> kMainArmNames = {
  "neck_arm", "large_arm", "middle_arm", "small_arm", "axial_arm", "claw_arm", "claw_tray"};
const std::vector<std::string> kPeripheralNames = {
  "sliding_table", "claw_tray_range", "claw_inner_range", "claw_metal_detection"};

const char * goalStatusText(uint8_t status)
{
  using GoalStatus = action_msgs::msg::GoalStatus;
  switch (status) {
    case GoalStatus::STATUS_ACCEPTED: return "ACCEPTED";
    case GoalStatus::STATUS_EXECUTING: return "EXECUTING";
    case GoalStatus::STATUS_CANCELING: return "CANCELING";
    case GoalStatus::STATUS_SUCCEEDED: return "SUCCEEDED";
    case GoalStatus::STATUS_CANCELED: return "CANCELED";
    case GoalStatus::STATUS_ABORTED: return "ABORTED";
    default: return "UNKNOWN";
  }
}
}  // namespace

StatusGatewayNode::StatusGatewayNode(const rclcpp::NodeOptions & options)
: Node("picker_status_gateway", options)
{
  loadParameters();
  diagnostics_sub_ = create_subscription<diagnostic_msgs::msg::DiagnosticArray>(
    diagnostics_topic_, rclcpp::QoS(100).best_effort(),
    std::bind(&StatusGatewayNode::onDiagnostics, this, std::placeholders::_1));
  battery_sub_ = create_subscription<BatteryState>(
    battery_topic_, rclcpp::QoS(10),
    std::bind(&StatusGatewayNode::onBatteryState, this, std::placeholders::_1));
  weight_sub_ = create_subscription<SJ101MWeight>(
    weight_topic_, rclcpp::QoS(10),
    std::bind(&StatusGatewayNode::onWeight, this, std::placeholders::_1));
  route_action_client_ = rclcpp_action::create_client<RoadNetNavigate>(this, route_action_name_);
  route_status_sub_ = create_subscription<action_msgs::msg::GoalStatusArray>(
    route_status_topic_, rclcpp::SystemDefaultsQoS(),
    std::bind(&StatusGatewayNode::onRouteStatus, this, std::placeholders::_1));
  route_feedback_sub_ = create_subscription<RoadNetNavigate::Impl::FeedbackMessage>(
    route_feedback_topic_, rclcpp::SystemDefaultsQoS(),
    std::bind(&StatusGatewayNode::onRouteFeedback, this, std::placeholders::_1));
  report_timer_ = create_wall_timer(
    std::chrono::milliseconds(report_period_ms_),
    std::bind(&StatusGatewayNode::onReportTimer, this));
  http_worker_ = std::thread(&StatusGatewayNode::httpWorkerLoop, this);
  RCLCPP_INFO(
    get_logger(), "status gateway started, diagnostics=%s battery=%s url=%s period=%dms",
    diagnostics_topic_.c_str(), battery_topic_.c_str(), backend_url_.c_str(), report_period_ms_);
}

StatusGatewayNode::~StatusGatewayNode()
{
  {
    std::lock_guard<std::mutex> lock(http_mutex_);
    stop_http_worker_ = true;
  }
  http_cv_.notify_one();
  if (http_worker_.joinable()) http_worker_.join();
}

void StatusGatewayNode::loadParameters()
{
  backend_url_ = declare_parameter<std::string>("backend_url", "");
  vehicle_id_ = declare_parameter<std::string>("vehicle_id", "");
  auth_key_ = declare_parameter<std::string>("auth_key", "");
  diagnostics_topic_ = declare_parameter<std::string>("diagnostics_topic", "/diagnostics");
  diagnostics_timeout_sec_ = std::max(0.1, declare_parameter<double>("diagnostics_timeout_sec", 3.0));
  report_period_ms_ = std::max<int64_t>(100, declare_parameter<int>("report_period_ms", 1000));
  http_timeout_ms_ = std::max<int64_t>(100, declare_parameter<int>("http_timeout_ms", 800));
  route_action_name_ = declare_parameter<std::string>("route_action_name", "road_net_navigate");
  route_status_topic_ = declare_parameter<std::string>(
    "route_status_topic", "/road_net_navigate/_action/status");
  route_feedback_topic_ = declare_parameter<std::string>(
    "route_feedback_topic", "/road_net_navigate/_action/feedback");
  battery_topic_ = declare_parameter<std::string>("battery_topic", "/picker_car/battery_state");
  weight_topic_ = declare_parameter<std::string>("weight_topic", "/picker_car/sj101m_weight");
  weight_unit_ = declare_parameter<std::string>("weight_unit", "kg");
  rated_load_kg_ = declare_parameter<double>("rated_load_kg", 0.0);
  weight_timeout_sec_ = std::max(0.1, declare_parameter<double>("weight_timeout_sec", 3.0));
  if (weight_unit_ != "kg" && weight_unit_ != "g") weight_unit_ = "kg";
}

void StatusGatewayNode::onDiagnostics(const diagnostic_msgs::msg::DiagnosticArray::SharedPtr msg)
{
  if (!msg) return;
  diagnostics_cache_.update(*msg);
}

void StatusGatewayNode::onBatteryState(const BatteryState::SharedPtr msg)
{
  if (!msg) return;
  std::lock_guard<std::mutex> lock(battery_mutex_);
  latest_battery_percent_ = std::isfinite(msg->percentage) ?
    std::optional<float>(msg->percentage) : std::nullopt;
}

void StatusGatewayNode::onWeight(const SJ101MWeight::SharedPtr msg)
{
  if (!msg) return;
  std::lock_guard<std::mutex> lock(weight_mutex_);
  weight_state_.received = true;
  weight_state_.stable = msg->stable;
  weight_state_.overload = msg->overload;
  weight_state_.updated_at = now();
  const double raw = static_cast<double>(msg->weight);
  if (!msg->valid || msg->overload || !std::isfinite(raw) || raw < 0.0) {
    weight_state_.valid = false;
    return;
  }
  if (!msg->stable) return;
  weight_state_.weight_kg = weight_unit_ == "g" ? raw / 1000.0 : raw;
  weight_state_.valid = true;
  weight_state_.last_valid_at = weight_state_.updated_at;
}

void StatusGatewayNode::onRouteStatus(const action_msgs::msg::GoalStatusArray::SharedPtr msg)
{
  if (!msg) return;
  std::lock_guard<std::mutex> lock(route_mutex_);
  route_state_.action_server_available = true;
  route_state_.state = msg->status_list.empty() ? "IDLE" : goalStatusText(msg->status_list.back().status);
}

void StatusGatewayNode::onRouteFeedback(const RoadNetNavigate::Impl::FeedbackMessage::SharedPtr msg)
{
  if (!msg) return;
  std::lock_guard<std::mutex> lock(route_mutex_);
  route_state_.action_server_available = true;
  route_state_.stage = msg->feedback.stage;
  route_state_.message = msg->feedback.message;
  route_state_.last_node_id = static_cast<int>(msg->feedback.last_node_id);
  route_state_.next_node_id = static_cast<int>(msg->feedback.next_node_id);
  route_state_.current_edge_id = static_cast<int>(msg->feedback.current_edge_id);
  route_state_.rerouted = msg->feedback.rerouted;
}

void StatusGatewayNode::onReportTimer()
{
  {
    std::lock_guard<std::mutex> lock(route_mutex_);
    const bool available = route_action_client_ &&
      route_action_client_->wait_for_action_server(std::chrono::milliseconds(0));
    route_state_.action_server_available = available;
    if (!available) {
      route_state_.state = "UNKNOWN";
      route_state_.stage = "-";
      route_state_.message = "导航服务不可用";
    }
  }
  const auto diagnostics = diagnostics_cache_.snapshot(diagnostics_timeout_sec_);
  for (const auto & pair : diagnostics) {
    const auto found = logged_levels_.find(pair.first);
    if (found != logged_levels_.end() && found->second == pair.second.level) continue;
    logged_levels_[pair.first] = pair.second.level;
    const auto & status = pair.second;
    if (status.level == DiagnosticStatus::OK) {
      RCLCPP_INFO(get_logger(), "%s 恢复正常", pair.first.c_str());
    } else if (status.level == DiagnosticStatus::ERROR) {
      RCLCPP_ERROR(get_logger(), "%s: %s", pair.first.c_str(), status.message.c_str());
    } else {
      RCLCPP_WARN(get_logger(), "%s: %s", pair.first.c_str(), status.message.c_str());
    }
  }
  if (!backend_url_.empty()) enqueuePayload(buildPayload().dump());
}

const StatusGatewayNode::DiagnosticStatus * StatusGatewayNode::findDiagnostic(
  const DiagnosticMap & diagnostics, const std::string & token) const
{
  if (token == "scan") {
    const auto found = diagnostics.find("base/lidar");
    return found == diagnostics.end() ? nullptr : &found->second;
  }
  const auto prefix = token.rfind("arm/", 0) == 0 ? token + "/" :
    "base/" + token + "/";
  const DiagnosticStatus * result = nullptr;
  for (const auto & pair : diagnostics) {
    if (pair.first.rfind(prefix, 0) != 0) continue;
    if (!result || picker_diagnostics::severity(pair.second.level) >
      picker_diagnostics::severity(result->level)) result = &pair.second;
  }
  return result;
}

std::string StatusGatewayNode::diagnosticValue(
  const DiagnosticStatus & status, const std::string & key) const
{
  for (const auto & value : status.values) {
    if (value.key == key) return value.value;
  }
  return {};
}

nlohmann::json StatusGatewayNode::buildDeviceJson(
  const std::string & name, const DiagnosticStatus * status) const
{
  if (!status) {
    return { {"name", name}, {"level", "UNKNOWN"}, {"timeSinceLastMsgSec", nullptr},
      {"lossRate", nullptr}, {"maxDisconnectSec", nullptr}, {"totalMsgs", nullptr},
      {"lostEvents", nullptr} };
  }
  const auto valueOrNull = [this, status](const std::string & key) -> nlohmann::json {
      const auto value = diagnosticValue(*status, key);
      if (value.empty()) return nullptr;
      try {
        const auto number = std::stod(value);
        return std::isfinite(number) ? nlohmann::json(number) : nlohmann::json(nullptr);
      } catch (const std::exception &) { return nullptr; }
    };
  return {
    {"name", name}, {"level", levelToString(status->level)},
    {"timeSinceLastMsgSec", valueOrNull("age_sec")},
    {"lossRate", valueOrNull("loss_rate")},
    {"maxDisconnectSec", valueOrNull("max_disconnect_sec")},
    {"totalMsgs", valueOrNull("total_msgs")}, {"lostEvents", valueOrNull("lost_events")},
  };
}

nlohmann::json StatusGatewayNode::buildDevicesJson(const DiagnosticMap & diagnostics) const
{
  auto result = nlohmann::json::array();
  for (const auto & name : {"scan", "imu", "encoder", "battery", "steering"}) {
    const auto status = picker_diagnostics::deviceStatus(diagnostics, name);
    result.push_back(buildDeviceJson(name, &status));
  }
  return result;
}

nlohmann::json StatusGatewayNode::buildBatteryJson(const DiagnosticMap & diagnostics) const
{
  std::optional<float> percent;
  {
    std::lock_guard<std::mutex> lock(battery_mutex_);
    percent = latest_battery_percent_;
  }
  const auto * status = findDiagnostic(diagnostics, "battery");
  return {
    {"percent", percent ? nlohmann::json(*percent) : nlohmann::json(nullptr)},
    {"level", status ? levelToString(status->level) : "UNKNOWN"},
  };
}

nlohmann::json StatusGatewayNode::buildArmGroupJson(
  const DiagnosticMap & diagnostics, const std::vector<std::string> & names) const
{
  nlohmann::json rows = nlohmann::json::array();
  for (const auto & name : names) {
    const auto * status = findDiagnostic(diagnostics, "arm/" + name);
    if (!status) continue;
    int fault_bits = 0;
    try { fault_bits = std::stoi(diagnosticValue(*status, "fault_code")); } catch (...) {
      try { fault_bits = std::stoi(diagnosticValue(*status, "fault_bits")); } catch (...) {}
    }
    auto row = buildDeviceJson(name, status);
    row["faultBits"] = fault_bits;
    row["message"] = status->message;
    rows.push_back(std::move(row));
  }
  return rows;
}

nlohmann::json StatusGatewayNode::buildArmFaultJson(const DiagnosticMap & diagnostics) const
{
  nlohmann::json names = nlohmann::json::array();
  int bits = 0;
  auto names_to_check = kMainArmNames;
  names_to_check.insert(names_to_check.end(), kPeripheralNames.begin(), kPeripheralNames.end());
  for (const auto & name : names_to_check) {
    const auto * status = findDiagnostic(diagnostics, "arm/" + name);
    if (!status || status->level == DiagnosticStatus::OK) continue;
    names.push_back(name);
    try { bits |= std::stoi(diagnosticValue(*status, "fault_code")); } catch (...) {}
  }
  return {{"names", names}, {"faultBits", bits}};
}

nlohmann::json StatusGatewayNode::buildArmJson(const DiagnosticMap & diagnostics) const
{
  const auto arm_statuses = picker_diagnostics::armStatuses(diagnostics);
  const auto level = picker_diagnostics::worstLevel(arm_statuses);
  const bool found = std::all_of(arm_statuses.begin(), arm_statuses.end(), [](const auto & pair) {
      return pair.second.level != DiagnosticStatus::STALE;
    });
  const bool normal = level == DiagnosticStatus::OK;
  return {
    {"serviceAvailable", found}, {"level", levelToString(level)},
    {"normal", found && normal}, {"faulty", level == DiagnosticStatus::ERROR}, {"mainArmCount", 7},
    {"fault", buildArmFaultJson(diagnostics)},
    {"mainArms", buildArmGroupJson(diagnostics, kMainArmNames)},
    {"peripherals", buildArmGroupJson(diagnostics, kPeripheralNames)},
  };
}

nlohmann::json StatusGatewayNode::buildRouteJson() const
{
  std::lock_guard<std::mutex> lock(route_mutex_);
  return {
    {"enabled", route_state_.action_server_available},
    {"actionServerAvailable", route_state_.action_server_available},
    {"state", route_state_.state}, {"stage", route_state_.stage}, {"message", route_state_.message},
    {"lastNodeId", route_state_.last_node_id}, {"nextNodeId", route_state_.next_node_id},
    {"currentEdgeId", route_state_.current_edge_id}, {"rerouted", route_state_.rerouted},
  };
}

nlohmann::json StatusGatewayNode::buildWeightJson() const
{
  std::lock_guard<std::mutex> lock(weight_mutex_);
  const bool timed_out = !weight_state_.received || !weight_state_.valid ||
    (now() - weight_state_.last_valid_at).seconds() > weight_timeout_sec_;
  const bool valid = weight_state_.valid && !timed_out;
  nlohmann::json result = {
    {"totalWeightKg", nullptr}, {"loadRatePercent", nullptr},
    {"weightStable", weight_state_.stable && !timed_out},
    {"weightOverload", weight_state_.overload && !timed_out}, {"weightValid", valid},
  };
  if (valid) {
    result["totalWeightKg"] = weight_state_.weight_kg;
    if (rated_load_kg_ > 0.0) {
      result["loadRatePercent"] = std::clamp(weight_state_.weight_kg / rated_load_kg_ * 100.0, 0.0, 100.0);
    }
  }
  return result;
}

std::string StatusGatewayNode::levelToString(uint8_t level) const
{
  switch (level) {
    case DiagnosticStatus::OK: return "OK";
    case DiagnosticStatus::WARN: return "WARN";
    case DiagnosticStatus::ERROR: return "ERROR";
    case DiagnosticStatus::STALE: return "UNKNOWN";
    default: return "UNKNOWN";
  }
}

uint8_t StatusGatewayNode::worstLevel(uint8_t lhs, uint8_t rhs) const
{
  const auto rank = [](uint8_t level) {
      switch (level) {
        case DiagnosticStatus::ERROR: return 4;
        case DiagnosticStatus::STALE: return 3;
        case DiagnosticStatus::WARN: return 2;
        case DiagnosticStatus::OK: return 1;
        default: return 0;
      }
    };
  return rank(lhs) >= rank(rhs) ? lhs : rhs;
}

nlohmann::json StatusGatewayNode::buildOverallJson(const DiagnosticMap & diagnostics) const
{
  uint8_t level = diagnostics.empty() ? DiagnosticStatus::STALE : DiagnosticStatus::OK;
  for (const auto & entry : diagnostics) level = worstLevel(level, entry.second.level);
  return {
    {"level", levelToString(level)},
    {"text", level == DiagnosticStatus::OK ? "系统正常" :
      level == DiagnosticStatus::WARN ? "系统警告" :
      level == DiagnosticStatus::ERROR ? "系统异常" : "状态未知"},
  };
}

nlohmann::json StatusGatewayNode::buildPayload()
{
  const auto diagnostics = diagnostics_cache_.snapshot(diagnostics_timeout_sec_);
  const auto weight = buildWeightJson();
  return {
    {"vehicleId", vehicle_id_}, {"authKey", auth_key_},
    {"status", {
      {"connected", std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto & pair) {
        return pair.second.level != DiagnosticStatus::STALE; })}, {"updatedAt", nowString()},
      {"overall", buildOverallJson(diagnostics)}, {"battery", buildBatteryJson(diagnostics)},
      {"devices", buildDevicesJson(diagnostics)}, {"arm", buildArmJson(diagnostics)},
      {"route", buildRouteJson()}, {"totalWeightKg", weight["totalWeightKg"]},
      {"loadRatePercent", weight["loadRatePercent"]}, {"weightStable", weight["weightStable"]},
      {"weightOverload", weight["weightOverload"]}, {"weightValid", weight["weightValid"]},
    }},
  };
}

std::string StatusGatewayNode::nowString() const
{
  const auto now = std::chrono::system_clock::now();
  const std::time_t time = std::chrono::system_clock::to_time_t(now);
  std::tm tm{};
  localtime_r(&time, &tm);
  std::ostringstream stream;
  stream << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
  return stream.str();
}

void StatusGatewayNode::enqueuePayload(std::string payload)
{
  {
    std::lock_guard<std::mutex> lock(http_mutex_);
    pending_payload_ = std::move(payload);
    has_pending_payload_ = true;
  }
  http_cv_.notify_one();
}

void StatusGatewayNode::httpWorkerLoop()
{
  bool failed = false;
  while (rclcpp::ok()) {
    std::string payload;
    {
      std::unique_lock<std::mutex> lock(http_mutex_);
      http_cv_.wait(lock, [this] { return stop_http_worker_ || has_pending_payload_; });
      if (stop_http_worker_) return;
      payload = std::move(pending_payload_);
      pending_payload_.clear();
      has_pending_payload_ = false;
    }
    long response_code = 0;
    std::string error_message;
    const bool success = postJson(payload, &response_code, &error_message);
    if (!success && !failed) {
      RCLCPP_WARN(get_logger(), "status report failed, http_code=%ld error=%s",
        response_code, error_message.c_str());
    } else if (success && failed) {
      RCLCPP_INFO(get_logger(), "status report recovered");
    }
    failed = !success;
  }
}

bool StatusGatewayNode::postJson(
  const std::string & payload, long * response_code, std::string * error_message) const
{
  if (backend_url_.empty()) {
    if (error_message) *error_message = "backend_url is empty";
    return false;
  }
  CURL * curl = curl_easy_init();
  if (!curl) {
    if (error_message) *error_message = "curl_easy_init failed";
    return false;
  }
  curl_slist * headers = curl_slist_append(nullptr, "Content-Type: application/json");
  char error_buffer[CURL_ERROR_SIZE] = {0};
  curl_easy_setopt(curl, CURLOPT_URL, backend_url_.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_POST, 1L);
  curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
  curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(payload.size()));
  curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(http_timeout_ms_));
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(http_timeout_ms_));
  curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error_buffer);
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
  const CURLcode result = curl_easy_perform(curl);
  long code = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
  if (response_code) *response_code = code;
  curl_slist_free_all(headers);
  curl_easy_cleanup(curl);
  if (result != CURLE_OK) {
    if (error_message) *error_message = error_buffer[0] ? error_buffer : curl_easy_strerror(result);
    return false;
  }
  if (code < 200 || code >= 300) {
    if (error_message) *error_message = "backend returned non-2xx";
    return false;
  }
  return true;
}

}  // namespace picker_status_gateway
