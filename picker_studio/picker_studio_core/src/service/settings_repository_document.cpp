#include "picker_studio/service/settings_repository.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>

#include <yaml-cpp/yaml.h>

#include "picker_studio/service/project_paths.hpp"
#include "settings_repository_document.hpp"

namespace picker_studio
{

namespace settings_detail
{

namespace fs = std::filesystem;

std::string trim(const std::string & value)
{
  const auto begin = value.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) {
    return "";
  }
  const auto end = value.find_last_not_of(" \t\r\n");
  return value.substr(begin, end - begin + 1U);
}

std::string toLower(std::string value)
{
  std::transform(value.begin(), value.end(), value.begin(), [](const unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return value;
}

bool contains(const std::string & text, const std::string & part)
{
  return text.find(part) != std::string::npos;
}

bool endsWith(const std::string & text, const std::string & suffix)
{
  return suffix.size() <= text.size() &&
         text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::vector<std::string> split(const std::string & text, const char delimiter)
{
  std::vector<std::string> parts;
  std::stringstream stream(text);
  std::string part;
  while (std::getline(stream, part, delimiter)) {
    parts.push_back(part);
  }
  return parts;
}

std::string join(
  const std::vector<std::string> & parts,
  const std::size_t begin,
  const char * delimiter = ".")
{
  std::string result;
  for (std::size_t i = begin; i < parts.size(); ++i) {
    if (!result.empty()) {
      result += delimiter;
    }
    result += parts[i];
  }
  return result;
}

std::size_t findOutsideQuotes(const std::string & text, const char needle, const std::size_t begin = 0U)
{
  char quote = 0;
  bool escaped = false;
  for (std::size_t i = begin; i < text.size(); ++i) {
    const char ch = text[i];
    if (escaped) {
      escaped = false;
      continue;
    }
    if (ch == '\\' && quote != 0) {
      escaped = true;
      continue;
    }
    if (ch == '\'' || ch == '"') {
      if (quote == 0) {
        quote = ch;
      } else if (quote == ch) {
        quote = 0;
      }
      continue;
    }
    if (quote == 0 && ch == needle) {
      return i;
    }
  }
  return std::string::npos;
}

std::string decodeValue(const std::string & raw, char & quote)
{
  const std::string value = trim(raw);
  quote = 0;
  if (value.size() >= 2U &&
    ((value.front() == '"' && value.back() == '"') ||
    (value.front() == '\'' && value.back() == '\'')))
  {
    quote = value.front();
    return value.substr(1, value.size() - 2U);
  }
  return value;
}

bool parseInteger(const std::string & value, long long & output)
{
  try {
    std::size_t consumed = 0;
    output = std::stoll(value, &consumed, 10);
    return consumed == value.size();
  } catch (const std::exception &) {
    return false;
  }
}

bool parseDouble(const std::string & value, double & output)
{
  try {
    std::size_t consumed = 0;
    output = std::stod(value, &consumed);
    return consumed == value.size() && std::isfinite(output);
  } catch (const std::exception &) {
    return false;
  }
}

SettingValueType inferType(const std::string & key, const std::string & value)
{
  const std::string lower_key = toLower(key);
  const std::string lower_value = toLower(value);
  if (contains(lower_key, "auth_key") || contains(lower_key, "password") ||
    contains(lower_key, "secret") || contains(lower_key, "token"))
  {
    return SettingValueType::Secret;
  }
  if (endsWith(lower_key, "_turn_direction") || endsWith(lower_key, "_feedback_direction") ||
    lower_key == "odom_node_encoder_direction")
  {
    return SettingValueType::Enum;
  }
  if (lower_value == "true" || lower_value == "false") {
    return SettingValueType::Boolean;
  }
  long long integer_value = 0;
  if (parseInteger(value, integer_value)) {
    return SettingValueType::Integer;
  }
  double double_value = 0.0;
  if (parseDouble(value, double_value)) {
    return SettingValueType::Double;
  }
  if (contains(lower_key, "file") || contains(lower_key, "_dir") ||
    contains(lower_key, "path") || contains(lower_key, "serial_name") ||
    contains(lower_key, "camera_name"))
  {
    return SettingValueType::Path;
  }
  return SettingValueType::String;
}

std::string inferGroup(const std::string & relative, const std::string & key_path)
{
  const std::string text = toLower(relative + "." + key_path);
  if (contains(text, "config/launch/") || contains(text, "picker_status_gateway")) {
    return "启动与上报";
  }
  if (contains(text, "picker_safety")) {
    return "安全监控";
  }
  if (contains(text, "config/navigation/") || contains(text, "config/localization/") ||
    contains(text, "config/route_planning/") ||
    contains(text, "ekf") || contains(text, "mapper") || contains(text, "slam"))
  {
    return "导航定位";
  }
  if (contains(text, ".arm.") || contains(text, "arm_") || contains(text, "camera_yolo") ||
    contains(text, "model."))
  {
    return "机械臂";
  }
  if (contains(text, "imu") || contains(text, "lidar") || contains(text, "lsn10") ||
    contains(text, "rfid") || contains(text, "battery") || contains(text, "weigh") ||
    contains(text, "range") || contains(text, "camera"))
  {
    return "传感器";
  }
  if (contains(text, "warehouse") || contains(text, "passageway") || contains(text, "bt_main")) {
    return "仓库任务";
  }
  return "车辆与底盘";
}

std::string inferLabel(const std::string & key)
{
  static const std::unordered_map<std::string, std::string> labels = {
    {"car_length", "车体长度"},
    {"car_width", "车体宽度"},
    {"car_height", "车体高度"},
    {"car_wheelbase", "轴距"},
    {"car_wheel_track", "轮距"},
    {"car_wheel_radius", "车轮半径"},
    {"car_wheel_encoder", "编码器每圈计数"},
    {"steering_straight_angle", "转向中位角"},
    {"use_ekf", "启用 EKF"},
    {"use_localization", "启用定位"},
    {"use_sim_time", "使用仿真时间"},
    {"autostart", "自动启动"},
    {"backend_url", "状态上报地址"},
    {"vehicle_id", "车辆 ID"},
    {"auth_key", "上报认证密钥"},
    {"report_period_ms", "状态上报周期"},
    {"http_timeout_ms", "HTTP 超时时间"},
    {"forward_speed", "前进速度"},
    {"reverse_speed", "倒车速度"},
    {"max_steer_angle", "最大转向角"},
    {"max_steer_rate", "最大转向变化率"},
    {"off_path_stop_enabled", "脱离路径停车"},
    {"max_path_deviation", "最大路径偏差"},
    {"off_path_confirm_duration_sec", "脱轨确认时间"},
    {"collision_stop_enabled", "启用碰撞停车"},
    {"controller_frequency", "导航控制频率"},
    {"terminal_reverse_speed", "终点倒车速度"},
    {"lookahead_dist_forward", "前进前视距离"},
    {"lookahead_dist_reverse", "倒车前视距离"},
    {"collision_check_distance_forward", "前向碰撞检测距离"},
    {"collision_check_distance_reverse", "后向碰撞检测距离"},
    {"min_turning_radius", "最小转弯半径"},
    {"steering_reposition_angle", "转向回中角"},
    {"steering_min_angle", "最小转向角"},
    {"steering_max_angle", "最大转向角"},
    {"car_id", "小车 ID"},
    {"scan.timeout_sec", "雷达超时"},
    {"imu.timeout_sec", "IMU 超时"},
    {"encoder.timeout_sec", "编码器超时"},
    {"battery.timeout_sec", "电池超时"},
    {"scan.fail_threshold", "雷达连续失败阈值"},
    {"imu.fail_threshold", "IMU 连续失败阈值"},
    {"encoder.fail_threshold", "编码器连续失败阈值"},
    {"steering.timeout_sec", "转向超时"},
    {"steering.fail_threshold", "转向连续失败阈值"},
    {"battery.warn_percent", "电量警告阈值"},
    {"battery.error_percent", "电量故障阈值"},
    {"arm.state_timeout_sec", "机械臂状态超时"},
    {"weight_timeout_sec", "重量数据超时"},
    {"rated_load_kg", "额定载荷"},
  };
  const auto it = labels.find(key);
  return it == labels.end() ? key : it->second;
}

bool inferAdvanced(const std::string & relative_path, const std::string & key_path)
{
  const std::string relative = toLower(relative_path);
  const std::string key = toLower(key_path);
  if (contains(relative, "picker_studio/picker_safety_params.yaml") ||
    contains(relative, "status_gateway") ||
    contains(relative, "vehicle/driver/parameters/"))
  {
    return false;
  }
  if (endsWith(relative, "vehicle/driver/pconfig_private.cfg")) {
    return !(key.rfind("car.", 0U) == 0U || key.rfind("arm.", 0U) == 0U);
  }
  if (endsWith(relative, "vehicle/driver/pconfig.cfg")) {
    if (key.rfind("odom_node_conf.", 0U) == 0U ||
      key.rfind("ctrl_trans_node_conf.", 0U) == 0U)
    {
      return false;
    }
    if (key.rfind("car.", 0U) == 0U) {
      return !(contains(key, "wheel") || contains(key, "steering") || contains(key, "imu") ||
               contains(key, "car_length") || contains(key, "car_width") ||
               contains(key, "car_height") || contains(key, "car_move_speed") ||
               contains(key, "car_origin"));
    }
    if (key.rfind("arm.", 0U) == 0U) {
      return !(contains(key, "motor") || contains(key, "servo") || contains(key, "angle") ||
               contains(key, "speed") || contains(key, "direction") || contains(key, "offset") ||
               contains(key, "length") || contains(key, "ratio") || contains(key, "tolerance"));
    }
  }
  static const std::vector<std::string> common_navigation_keys = {
    "controller_frequency", "xy_goal_tolerance", "yaw_goal_tolerance",
    "max_steer_angle", "max_steer_rate", "forward_speed", "reverse_speed",
    "terminal_reverse_speed", "lookahead_dist_forward", "lookahead_dist_reverse",
    "collision_stop_enabled", "collision_check_distance_forward",
    "collision_check_distance_reverse", "min_turning_radius", "roadnet_file",
  };
  if (contains(relative, "navigation/nav2/nav2_params.yaml")) {
    return std::none_of(common_navigation_keys.begin(), common_navigation_keys.end(),
      [&key](const auto & item) {return endsWith(key, "." + item) || key == item;});
  }
  if (contains(relative, "launch/")) return false;
  return true;
}

std::string inferUnit(const std::string & relative, const std::string & key)
{
  const std::string lower = toLower(key);
  if (endsWith(lower, "_ms") || contains(lower, "period_ms") || contains(lower, "timeout_ms")) {
    return "ms";
  }
  if (endsWith(lower, "_sec") || lower == "transform_tolerance") {
    return "s";
  }
  if (contains(lower, "percent")) {
    return "%";
  }
  if (contains(lower, "angle") || contains(lower, "_yaw_deg") ||
    contains(lower, "_roll_deg") || contains(lower, "_pitch_deg"))
  {
    return "deg";
  }
  if (contains(relative, "pconfig") &&
    (endsWith(lower, "_x") || endsWith(lower, "_y") || endsWith(lower, "_z") ||
    contains(lower, "length") || contains(lower, "width") || contains(lower, "height") ||
    contains(lower, "depth") || contains(lower, "radius")))
  {
    return "mm";
  }
  if (contains(lower, "speed") && contains(relative, "nav2")) {
    return "m/s";
  }
  if (lower == "yaw_goal_tolerance" || contains(lower, "_rad")) {
    return "rad";
  }
  if (contains(lower, "distance") || contains(lower, "wheelbase") ||
    contains(lower, "axle_offset") || contains(lower, "deviation") ||
    lower == "xy_goal_tolerance")
  {
    return "m";
  }
  if (contains(lower, "frequency") || endsWith(lower, "_rate_hz")) {
    return "Hz";
  }
  return "";
}

void applyMetadata(SettingDefinition & setting)
{
  setting.group = inferGroup(setting.relative_path, setting.key_path);
  setting.label = inferLabel(setting.key);
  setting.unit = inferUnit(setting.relative_path, setting.key);
  setting.value_type = inferType(setting.key, setting.value);
  setting.advanced = inferAdvanced(setting.relative_path, setting.key_path);

  const std::string relative = toLower(setting.relative_path);
  const auto path = split(setting.key_path, '.');
  if (setting.value_type == SettingValueType::Enum) {
    setting.enum_values = {"-1", "1"};
  }
  if (toLower(setting.key) == "weight_unit") {
    setting.value_type = SettingValueType::Enum;
    setting.enum_values = {"kg", "g"};
  }
  if (contains(setting.key, "percent")) {
    setting.minimum = 0.0;
    setting.maximum = 100.0;
  } else if (contains(setting.key, "baud_rate") || contains(setting.key, "frequency") ||
    contains(setting.key, "_rate_hz"))
  {
    setting.minimum = 0.0;
  }

  const std::string key = toLower(setting.key);
  const auto set_range = [&setting](const double minimum, const double maximum) {
      setting.minimum = minimum;
      setting.maximum = maximum;
    };
  if (key == "forward_speed") set_range(0.0, 1.0);
  else if (key == "reverse_speed" || key == "terminal_reverse_speed") set_range(-1.0, 0.0);
  else if (key == "max_steer_angle") set_range(0.0, 1.2);
  else if (key == "max_steer_rate") set_range(0.0, 5.0);
  else if (contains(key, "lookahead_dist") || contains(key, "collision_check_distance")) {
    set_range(0.0, 5.0);
  } else if (key == "xy_goal_tolerance") set_range(0.01, 2.0);
  else if (key == "yaw_goal_tolerance") set_range(0.01, 3.141593);
  else if (key == "min_turning_radius") set_range(0.1, 10.0);
  else if (key == "controller_frequency") set_range(1.0, 100.0);
  else if (contains(key, "timeout_sec")) set_range(0.05, 120.0);
  else if (contains(key, "report_period_ms") || contains(key, "http_timeout_ms")) {
    set_range(50.0, 60000.0);
  }

  if (contains(relative, "pconfig.cfg") || contains(relative, "pconfig_private.cfg")) {
    setting.apply_mode = SettingApplyMode::RestartStack;
    return;
  }
  if (contains(relative, "launch/")) {
    setting.apply_mode = SettingApplyMode::RestartStack;
    return;
  }
  const auto ros_it = std::find(path.begin(), path.end(), "ros__parameters");
  if (ros_it != path.end()) {
    const std::size_t ros_index = static_cast<std::size_t>(std::distance(path.begin(), ros_it));
    if (ros_index > 0U && ros_index + 1U < path.size()) {
      if ((path.front() == "controller_server" &&
        (path[ros_index + 1U] == "FollowPath" ||
        path[ros_index + 1U] == "FinalAlignmentFollowPath")))
      {
        setting.apply_mode = SettingApplyMode::Live;
        setting.runtime_node = "/" + path.front();
        setting.runtime_parameter = join(path, ros_index + 1U);
        return;
      }
      setting.apply_mode = SettingApplyMode::RestartNode;
      setting.runtime_node = "/" + path.front();
      setting.runtime_parameter = join(path, ros_index + 1U);
      return;
    }
  }

  setting.apply_mode = contains(relative, "vehicle/driver/parameters/") ?
    SettingApplyMode::RestartNode : SettingApplyMode::FileOnly;
}

bool readFile(const fs::path & path, ParsedFile & document, std::string & error)
{
  std::ifstream input(path, std::ios::binary);
  if (!input.is_open()) {
    error = "无法读取配置文件: " + path.string();
    return false;
  }
  std::ostringstream buffer;
  buffer << input.rdbuf();
  const std::string content = buffer.str();
  document.trailing_newline = !content.empty() && content.back() == '\n';
  document.lines.clear();
  std::stringstream stream(content);
  std::string line;
  while (std::getline(stream, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    document.lines.push_back(line);
  }
  return true;
}

void addParsedSetting(
  ParsedFile & document,
  SettingDefinition setting,
  const std::size_t line_index,
  const std::size_t value_begin,
  const std::size_t value_end,
  const char quote)
{
  setting.id = setting.relative_path + "#" + setting.key_path;
  const auto duplicate = std::find_if(
    document.settings.begin(), document.settings.end(),
    [&](const ParsedSetting & entry) {return entry.setting.id == setting.id;});
  if (duplicate != document.settings.end()) {
    setting.id += "@" + std::to_string(line_index + 1U);
  }
  applyMetadata(setting);
  document.settings.push_back(ParsedSetting{
      std::move(setting), line_index, value_begin, value_end, quote});
}

bool parseIniFile(
  const fs::path & path,
  const std::string & relative,
  ParsedFile & document,
  std::string & error)
{
  if (!readFile(path, document, error)) {
    return false;
  }
  std::string section;
  for (std::size_t i = 0; i < document.lines.size(); ++i) {
    const std::string & line = document.lines[i];
    const std::string stripped = trim(line);
    if (stripped.empty() || stripped.front() == ';') {
      continue;
    }
    if (stripped.front() == '[' && stripped.back() == ']') {
      section = stripped.substr(1, stripped.size() - 2U);
      continue;
    }
    std::size_t content_begin = line.find_first_not_of(" \t");
    bool commented_out = false;
    if (content_begin != std::string::npos && line[content_begin] == '#') {
      commented_out = true;
      ++content_begin;
      while (content_begin < line.size() &&
        std::isspace(static_cast<unsigned char>(line[content_begin])))
      {
        ++content_begin;
      }
    }
    const auto delimiter = findOutsideQuotes(line, '=', content_begin);
    if (section.empty() || delimiter == std::string::npos) {
      continue;
    }
    const std::string key = trim(line.substr(content_begin, delimiter - content_begin));
    std::size_t value_begin = delimiter + 1U;
    while (value_begin < line.size() && std::isspace(static_cast<unsigned char>(line[value_begin]))) {
      ++value_begin;
    }
    const auto comment = findOutsideQuotes(line, '#', value_begin);
    std::size_t value_end = comment == std::string::npos ? line.size() : comment;
    while (value_end > value_begin &&
      std::isspace(static_cast<unsigned char>(line[value_end - 1U])))
    {
      --value_end;
    }
    if (key.empty() || value_begin >= value_end) {
      continue;
    }
    char quote = 0;
    const std::string value = decodeValue(line.substr(value_begin, value_end - value_begin), quote);
    SettingDefinition setting;
    setting.source_path = path.string();
    setting.relative_path = relative;
    setting.key_path = section + "." + key;
    setting.key = key;
    setting.value = value;
    setting.original_value = value;
    setting.commented_out = commented_out;
    addParsedSetting(document, std::move(setting), i, value_begin, value_end, quote);
  }
  return true;
}

bool parseYamlFile(
  const fs::path & path,
  const std::string & relative,
  ParsedFile & document,
  std::string & error)
{
  if (!readFile(path, document, error)) {
    return false;
  }
  std::vector<std::pair<std::size_t, std::string>> stack;
  for (std::size_t i = 0; i < document.lines.size(); ++i) {
    const std::string & line = document.lines[i];
    const auto first = line.find_first_not_of(' ');
    if (first == std::string::npos || line[first] == '-') {
      continue;
    }
    std::size_t content_begin = first;
    bool commented_out = false;
    if (line[content_begin] == '#') {
      commented_out = true;
      ++content_begin;
      while (content_begin < line.size() &&
        std::isspace(static_cast<unsigned char>(line[content_begin])))
      {
        ++content_begin;
      }
    }
    const auto delimiter = findOutsideQuotes(line, ':', content_begin);
    if (delimiter == std::string::npos) {
      continue;
    }
    const std::size_t indent = first;
    while (!stack.empty() && indent <= stack.back().first) {
      stack.pop_back();
    }
    const std::string key = trim(line.substr(content_begin, delimiter - content_begin));
    if (key.empty()) {
      continue;
    }
    std::size_t value_begin = delimiter + 1U;
    while (value_begin < line.size() && std::isspace(static_cast<unsigned char>(line[value_begin]))) {
      ++value_begin;
    }
    const auto comment = findOutsideQuotes(line, '#', value_begin);
    std::size_t value_end = comment == std::string::npos ? line.size() : comment;
    while (value_end > value_begin &&
      std::isspace(static_cast<unsigned char>(line[value_end - 1U])))
    {
      --value_end;
    }
    const std::string raw = value_begin < value_end ?
      line.substr(value_begin, value_end - value_begin) : "";
    if (raw.empty()) {
      if (!commented_out) {
        stack.emplace_back(indent, key);
      }
      continue;
    }
    if (!commented_out &&
      (raw == "|" || raw == ">" || raw.front() == '[' || raw.front() == '{'))
    {
      continue;
    }
    std::vector<std::string> path_parts;
    for (const auto & item : stack) {
      path_parts.push_back(item.second);
    }
    path_parts.push_back(key);
    char quote = 0;
    const std::string value = decodeValue(raw, quote);
    SettingDefinition setting;
    setting.source_path = path.string();
    setting.relative_path = relative;
    setting.key_path = join(path_parts, 0U);
    setting.key = key;
    setting.value = value;
    setting.original_value = value;
    setting.commented_out = commented_out;
    addParsedSetting(document, std::move(setting), i, value_begin, value_end, quote);
  }
  return true;
}

bool parseConfigFile(
  const fs::path & path,
  const fs::path & config_root,
  ParsedFile & document,
  std::string & error)
{
  std::error_code ec;
  const auto config_relative = fs::relative(path, config_root, ec);
  if (ec || config_relative.empty() || *config_relative.begin() == "..") {
    error = "无法计算配置相对路径: " + path.string();
    return false;
  }
  const std::string relative = (fs::path("config") / config_relative).generic_string();
  document.settings.clear();
  if (toLower(path.extension().string()) == ".cfg") {
    return parseIniFile(path, relative, document, error);
  }
  return parseYamlFile(path, relative, document, error);
}

bool isConfigFile(const fs::path & path)
{
  const std::string name = toLower(path.filename().string());
  const std::string extension = toLower(path.extension().string());
  if (contains(name, ".bak") || contains(name, ".backup") || name == "pconfig_private_template.cfg") {
    return false;
  }
  return extension == ".cfg" || extension == ".yaml" || extension == ".yml";
}

std::string serializeValue(const SettingDefinition & setting, const char quote)
{
  if (setting.value_type == SettingValueType::Boolean) {
    return toLower(setting.value) == "true" ? "true" : "false";
  }
  if (quote != 0) {
    return std::string(1, quote) + setting.value + std::string(1, quote);
  }
  if (setting.value_type == SettingValueType::String ||
    setting.value_type == SettingValueType::Path ||
    setting.value_type == SettingValueType::Secret)
  {
    if (setting.value.empty() || setting.value.find_first_of(" #:[]{}") != std::string::npos) {
      std::string escaped = setting.value;
      std::size_t pos = 0;
      while ((pos = escaped.find('"', pos)) != std::string::npos) {
        escaped.insert(pos, "\\");
        pos += 2U;
      }
      return "\"" + escaped + "\"";
    }
  }
  return setting.value;
}

std::string fileContent(const ParsedFile & document)
{
  std::ostringstream output;
  for (std::size_t i = 0; i < document.lines.size(); ++i) {
    output << document.lines[i];
    if (i + 1U < document.lines.size() || document.trailing_newline) {
      output << '\n';
    }
  }
  return output.str();
}

std::string timestamp()
{
  const auto now = std::chrono::system_clock::now();
  const std::time_t time = std::chrono::system_clock::to_time_t(now);
  std::tm local{};
  localtime_r(&time, &local);
  std::ostringstream stream;
  stream << std::put_time(&local, "%Y%m%d_%H%M%S");
  return stream.str();
}

}  // namespace settings_detail

}  // namespace picker_studio
