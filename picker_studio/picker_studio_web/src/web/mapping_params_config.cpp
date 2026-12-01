#include "mapping_params_config.hpp"

#include <cmath>
#include <fstream>
#include <limits>
#include <mutex>
#include <sstream>
#include <unistd.h>

#include <yaml-cpp/yaml.h>

namespace picker_studio::web_detail
{
namespace
{

enum class ValueType { kBool, kInteger, kNumber, kString };

struct Definition
{
  const char * name;
  ValueType type;
  double minimum;
  double maximum;
};

// These fields are the online async slam_toolbox controls used during mapping.
constexpr Definition kDefinitions[] = {
  {"scan_topic", ValueType::kString, 0.0, 0.0},
  {"odom_frame", ValueType::kString, 0.0, 0.0},
  {"map_frame", ValueType::kString, 0.0, 0.0},
  {"base_frame", ValueType::kString, 0.0, 0.0},
  {"throttle_scans", ValueType::kInteger, 1.0, 100.0},
  {"transform_publish_period", ValueType::kNumber, 0.0, 10.0},
  {"map_update_interval", ValueType::kNumber, 0.1, 60.0},
  {"resolution", ValueType::kNumber, 0.005, 0.5},
  {"min_laser_range", ValueType::kNumber, 0.0, 100.0},
  {"max_laser_range", ValueType::kNumber, 0.1, 100.0},
  {"minimum_time_interval", ValueType::kNumber, 0.0, 10.0},
  {"tf_buffer_duration", ValueType::kNumber, 1.0, 300.0},
  {"use_scan_matching", ValueType::kBool, 0.0, 0.0},
  {"use_scan_barycenter", ValueType::kBool, 0.0, 0.0},
  {"minimum_travel_distance", ValueType::kNumber, 0.0, 10.0},
  {"minimum_travel_heading", ValueType::kNumber, 0.0, 3.2},
  {"scan_buffer_size", ValueType::kInteger, 1.0, 100.0},
  {"scan_buffer_maximum_scan_distance", ValueType::kNumber, 0.1, 100.0},
  {"link_scan_maximum_distance", ValueType::kNumber, 0.1, 20.0},
  {"loop_search_maximum_distance", ValueType::kNumber, 0.1, 100.0},
  {"do_loop_closing", ValueType::kBool, 0.0, 0.0},
  {"loop_match_minimum_chain_size", ValueType::kInteger, 1.0, 100.0},
  {"loop_match_maximum_variance_coarse", ValueType::kNumber, 0.0, 100.0},
  {"loop_match_minimum_response_coarse", ValueType::kNumber, 0.0, 1.0},
  {"loop_match_minimum_response_fine", ValueType::kNumber, 0.0, 1.0},
  {"correlation_search_space_dimension", ValueType::kNumber, 0.01, 10.0},
  {"correlation_search_space_resolution", ValueType::kNumber, 0.001, 1.0},
  {"loop_search_space_dimension", ValueType::kNumber, 0.01, 20.0},
  {"loop_search_space_resolution", ValueType::kNumber, 0.001, 1.0},
  {"distance_variance_penalty", ValueType::kNumber, 0.0, 100.0},
  {"angle_variance_penalty", ValueType::kNumber, 0.0, 100.0},
  {"occupancy_threshold", ValueType::kNumber, 0.0, 1.0},
};

const Definition * definitionFor(const std::string & name)
{
  for (const auto & definition : kDefinitions) {
    if (name == definition.name) return &definition;
  }
  return nullptr;
}

YAML::Node parametersNode(const YAML::Node & root)
{
  if (!root["slam_toolbox"] || !root["slam_toolbox"].IsMap() ||
    !root["slam_toolbox"]["ros__parameters"] ||
    !root["slam_toolbox"]["ros__parameters"].IsMap())
  {
    return {};
  }
  return root["slam_toolbox"]["ros__parameters"];
}

Json valueJson(const YAML::Node & value, const Definition & definition)
{
  try {
    switch (definition.type) {
      case ValueType::kBool: return value.as<bool>();
      case ValueType::kInteger: return value.as<int>();
      case ValueType::kNumber: return value.as<double>();
      case ValueType::kString: return value.as<std::string>();
    }
  } catch (const YAML::Exception &) {
  }
  return nullptr;
}

bool validateValue(
  const std::string & name, const Json & value, const Definition & definition, std::string & error)
{
  const auto label = "mapping." + name;
  if (definition.type == ValueType::kBool) {
    if (!value.is_boolean()) {
      error = label + " 必须是布尔值";
      return false;
    }
    return true;
  }
  if (definition.type == ValueType::kString) {
    if (!value.is_string() || value.get<std::string>().empty()) {
      error = label + " 必须是非空字符串";
      return false;
    }
    return true;
  }
  if (!value.is_number()) {
    error = label + " 必须是数字";
    return false;
  }
  const double number = value.get<double>();
  if (!std::isfinite(number) || number < definition.minimum || number > definition.maximum) {
    std::ostringstream stream;
    stream << label << " 超出范围 [" << definition.minimum << ", " << definition.maximum << "]";
    error = stream.str();
    return false;
  }
  if (definition.type == ValueType::kInteger && std::floor(number) != number) {
    error = label + " 必须是整数";
    return false;
  }
  return true;
}

Json readParameters(const YAML::Node & root, std::string & error)
{
  const auto parameters = parametersNode(root);
  if (!parameters) {
    error = "缺少 slam_toolbox.ros__parameters";
    return {};
  }
  Json result = Json::object();
  for (const auto & definition : kDefinitions) {
    const auto value = parameters[definition.name];
    if (!value) continue;
    const auto json = valueJson(value, definition);
    if (json.is_null()) {
      error = std::string("参数类型无效: ") + definition.name;
      return {};
    }
    result[definition.name] = json;
  }
  return result;
}

bool loadRoot(const std::filesystem::path & path, YAML::Node & root, std::string & error)
{
  try {
    root = YAML::LoadFile(path.string());
    if (!parametersNode(root)) {
      error = "缺少 slam_toolbox.ros__parameters";
      return false;
    }
    return true;
  } catch (const YAML::Exception & exception) {
    error = "读取建图参数失败: " + std::string(exception.what());
    return false;
  } catch (const std::exception & exception) {
    error = "读取建图配置失败: " + std::string(exception.what());
    return false;
  }
}

}  // namespace

Json loadMappingParams(const std::filesystem::path & path, std::string & error)
{
  YAML::Node root;
  if (!loadRoot(path, root, error)) return {};
  return readParameters(root, error);
}

bool saveMappingParamsAtomic(
  const std::filesystem::path & path, const Json & values, Json & saved, std::string & error)
{
  if (!values.is_object()) {
    error = "建图参数必须是对象";
    return false;
  }
  YAML::Node root;
  if (!loadRoot(path, root, error)) return false;
  auto parameters = parametersNode(root);
  for (const auto & item : values.items()) {
    const auto * definition = definitionFor(item.key());
    if (!definition) {
      error = "不允许修改建图参数: " + item.key();
      return false;
    }
    if (!validateValue(item.key(), item.value(), *definition, error)) return false;
    switch (definition->type) {
      case ValueType::kBool: parameters[item.key()] = item.value().get<bool>(); break;
      case ValueType::kInteger: parameters[item.key()] = item.value().get<int>(); break;
      case ValueType::kNumber: parameters[item.key()] = item.value().get<double>(); break;
      case ValueType::kString: parameters[item.key()] = item.value().get<std::string>(); break;
    }
  }
  // The web console starts the online async mapper, so this file must remain in mapping mode.
  parameters["mode"] = "mapping";
  static std::mutex save_mutex;
  std::lock_guard<std::mutex> lock(save_mutex);
  const auto temporary = path.string() + ".tmp." + std::to_string(static_cast<long long>(::getpid()));
  try {
    std::filesystem::create_directories(path.parent_path());
    YAML::Emitter emitter;
    emitter << root;
    std::ofstream stream(temporary, std::ios::out | std::ios::trunc);
    if (!stream) {
      error = "无法打开建图参数临时文件";
      return false;
    }
    stream << emitter.c_str() << '\n';
    stream.flush();
    if (!stream) {
      error = "写入建图参数失败";
      stream.close();
      std::filesystem::remove(temporary);
      return false;
    }
    stream.close();
    std::filesystem::rename(temporary, path);
    saved = readParameters(root, error);
    return !saved.is_discarded() && error.empty();
  } catch (const YAML::Exception & exception) {
    error = "写入建图参数失败: " + std::string(exception.what());
  } catch (const std::exception & exception) {
    error = "保存建图参数失败: " + std::string(exception.what());
  }
  std::error_code ignored;
  std::filesystem::remove(temporary, ignored);
  return false;
}

}  // namespace picker_studio::web_detail
