#include "static_tf_config.hpp"

#include <cmath>
#include <fstream>
#include <limits>
#include <mutex>
#include <sstream>
#include <system_error>
#include <unistd.h>

#include <yaml-cpp/yaml.h>

namespace picker_studio::web_detail
{
namespace
{

constexpr const char * kImuParent = "base_link";
constexpr const char * kImuChild = "imu_link";
constexpr const char * kLidarParent = "base_link";
constexpr const char * kLidarChild = "laser_link";

bool readNumber(const Json & entry, const char * sensor, const char * field, double & value,
  std::string & error)
{
  if (!entry.contains(field) || !entry.at(field).is_number()) {
    error = std::string(sensor) + "." + field + " 必须是数字";
    return false;
  }
  value = entry.at(field).get<double>();
  if (!std::isfinite(value)) {
    error = std::string(sensor) + "." + field + " 必须是有限数字";
    return false;
  }
  const bool angle = std::string(field).find("_deg") != std::string::npos;
  const double limit = angle ? 180.0 : 10.0;
  if (std::abs(value) > limit) {
    std::ostringstream stream;
    stream << sensor << "." << field << " 超出范围 [-" << limit << ", " << limit << "]";
    error = stream.str();
    return false;
  }
  return true;
}

bool readEntry(const Json & input, const char * sensor, const char * parent, const char * child,
  StaticTfEntry & output, std::string & error)
{
  if (!input.is_object()) {
    error = std::string(sensor) + " 必须是对象";
    return false;
  }
  for (const auto & item : input.items()) {
    const auto & key = item.key();
    if (key != "parent_frame" && key != "child_frame" && key != "x" && key != "y" &&
      key != "z" && key != "roll_deg" && key != "pitch_deg" && key != "yaw_deg")
    {
      error = std::string(sensor) + " 不允许字段 " + key;
      return false;
    }
  }
  for (const auto & key : {"x", "y", "z", "roll_deg", "pitch_deg", "yaw_deg"}) {
    if (!input.contains(key)) {
      error = std::string(sensor) + " 缺少字段 " + key;
      return false;
    }
  }
  for (const auto & key : {"parent_frame", "child_frame"}) {
    if (input.contains(key) && !input.at(key).is_string()) {
      error = std::string(sensor) + "." + key + " 必须是字符串";
      return false;
    }
  }
  if (input.contains("parent_frame") && input.at("parent_frame") != parent) {
    error = std::string(sensor) + ".parent_frame 必须为 " + parent;
    return false;
  }
  if (input.contains("child_frame") && input.at("child_frame") != child) {
    error = std::string(sensor) + ".child_frame 必须为 " + child;
    return false;
  }
  output.parent_frame = parent;
  output.child_frame = child;
  for (auto field : {"x", "y", "z", "roll_deg", "pitch_deg", "yaw_deg"}) {
    double value = 0.0;
    if (!readNumber(input, sensor, field, value, error)) return false;
    if (std::string(field) == "x") output.x = value;
    else if (std::string(field) == "y") output.y = value;
    else if (std::string(field) == "z") output.z = value;
    else if (std::string(field) == "roll_deg") output.roll_deg = value;
    else if (std::string(field) == "pitch_deg") output.pitch_deg = value;
    else output.yaw_deg = value;
  }
  return true;
}

Json entryJson(const StaticTfEntry & entry)
{
  return {
    {"parent_frame", entry.parent_frame}, {"child_frame", entry.child_frame},
    {"x", entry.x}, {"y", entry.y}, {"z", entry.z},
    {"roll_deg", entry.roll_deg}, {"pitch_deg", entry.pitch_deg}, {"yaw_deg", entry.yaw_deg}};
}

Json yamlEntryJson(const YAML::Node & entry)
{
  Json result = Json::object();
  if (!entry || !entry.IsMap()) return result;
  for (const auto & field : {"parent_frame", "child_frame", "x", "y", "z",
    "roll_deg", "pitch_deg", "yaw_deg"})
  {
    if (!entry[field]) continue;
    try {
      if (std::string(field) == "parent_frame" || std::string(field) == "child_frame") {
        result[field] = entry[field].as<std::string>();
      } else {
        result[field] = entry[field].as<double>();
      }
    } catch (const YAML::Exception &) {
      result[field] = nullptr;
    }
  }
  return result;
}

}  // namespace

StaticTfConfig defaultStaticTfConfig()
{
  StaticTfConfig result;
  result.imu = {kImuParent, kImuChild, 0.0, 0.0, 0.322, 0.0, 0.0, 0.0};
  result.lidar = {kLidarParent, kLidarChild, 0.0, 0.0, 0.0, 180.0, 0.0, 0.0};
  return result;
}

Json staticTfConfigJson(const StaticTfConfig & config)
{
  return {{"imu", entryJson(config.imu)}, {"lidar", entryJson(config.lidar)}};
}

bool validateStaticTfJson(const Json & input, StaticTfConfig & output, std::string & error)
{
  if (!input.is_object()) {
    error = "static_tf 必须是对象";
    return false;
  }
  for (const auto & key : {"imu", "lidar"}) {
    if (!input.contains(key)) {
      error = std::string("static_tf 缺少传感器 ") + key;
      return false;
    }
  }
  for (const auto & item : input.items()) {
    if (item.key() != "imu" && item.key() != "lidar") {
      error = "不允许的传感器 " + item.key();
      return false;
    }
  }
  if (!readEntry(input.at("imu"), "imu", kImuParent, kImuChild, output.imu, error)) return false;
  if (!readEntry(input.at("lidar"), "lidar", kLidarParent, kLidarChild, output.lidar, error)) return false;
  return true;
}

bool loadStaticTfConfig(
  const std::filesystem::path & path, StaticTfConfig & output, std::string & error)
{
  try {
    const auto root = YAML::LoadFile(path.string());
    if (!root["static_tf"] || !root["static_tf"].IsMap()) {
      error = "缺少 static_tf 配置根节点";
      return false;
    }
    Json input = Json::object();
    const auto static_tf = root["static_tf"];
    for (const auto & item : static_tf) {
      const auto key = item.first.as<std::string>();
      if (key != "imu" && key != "lidar") {
        error = "不允许的传感器 " + key;
        return false;
      }
    }
    if (static_tf["imu"]) input["imu"] = yamlEntryJson(static_tf["imu"]);
    if (static_tf["lidar"]) input["lidar"] = yamlEntryJson(static_tf["lidar"]);
    for (const auto & sensor : {"imu", "lidar"}) {
      if (!input[sensor].contains("parent_frame") || !input[sensor].contains("child_frame")) {
        error = std::string(sensor) + " 缺少 parent_frame 或 child_frame";
        return false;
      }
    }
    return validateStaticTfJson(input, output, error);
  } catch (const YAML::Exception & exception) {
    error = "读取 YAML 失败: " + std::string(exception.what());
    return false;
  } catch (const std::exception & exception) {
    error = "读取配置失败: " + std::string(exception.what());
    return false;
  }
}

bool saveStaticTfConfigAtomic(
  const std::filesystem::path & path, const StaticTfConfig & config, std::string & error)
{
  static std::mutex save_mutex;
  std::lock_guard<std::mutex> lock(save_mutex);
  const auto temporary = path.string() + ".tmp." + std::to_string(static_cast<long long>(::getpid()));
  try {
    std::filesystem::create_directories(path.parent_path());
    YAML::Emitter emitter;
    emitter << YAML::BeginMap << YAML::Key << "static_tf" << YAML::Value << YAML::BeginMap;
    for (const auto & item : {std::pair<const char *, const StaticTfEntry *>("imu", &config.imu),
      {"lidar", &config.lidar}})
    {
      const auto & entry = *item.second;
      emitter << YAML::Key << item.first << YAML::Value << YAML::BeginMap
              << YAML::Key << "parent_frame" << YAML::Value << entry.parent_frame
              << YAML::Key << "child_frame" << YAML::Value << entry.child_frame
              << YAML::Key << "x" << YAML::Value << entry.x
              << YAML::Key << "y" << YAML::Value << entry.y
              << YAML::Key << "z" << YAML::Value << entry.z
              << YAML::Key << "roll_deg" << YAML::Value << entry.roll_deg
              << YAML::Key << "pitch_deg" << YAML::Value << entry.pitch_deg
              << YAML::Key << "yaw_deg" << YAML::Value << entry.yaw_deg
              << YAML::EndMap;
    }
    emitter << YAML::EndMap << YAML::EndMap;
    std::ofstream stream(temporary, std::ios::out | std::ios::trunc);
    if (!stream) {
      error = "无法打开临时配置文件";
      return false;
    }
    stream << emitter.c_str() << '\n';
    stream.flush();
    if (!stream) {
      error = "写入临时配置文件失败";
      stream.close();
      std::filesystem::remove(temporary);
      return false;
    }
    stream.close();
    std::filesystem::rename(temporary, path);
    return true;
  } catch (const std::exception & exception) {
    error = "保存配置失败: " + std::string(exception.what());
    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    return false;
  }
}

}  // namespace picker_studio::web_detail
