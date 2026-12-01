#include "picker_studio/codec/bt_task_table_codec.hpp"

#include <cctype>
#include <fstream>
#include <optional>
#include <sstream>
#include <unordered_map>

#include <yaml-cpp/yaml.h>

namespace picker_studio
{

namespace
{

std::string trim(const std::string & value)
{
  std::size_t begin = 0;
  while (begin < value.size() && std::isspace(static_cast<unsigned char>(value[begin]))) {
    ++begin;
  }

  std::size_t end = value.size();
  while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1U]))) {
    --end;
  }
  return value.substr(begin, end - begin);
}

std::vector<std::string> splitAndTrim(const std::string & text, const char delimiter)
{
  std::vector<std::string> parts;
  std::stringstream stream(text);
  std::string item;
  while (std::getline(stream, item, delimiter)) {
    parts.push_back(trim(item));
  }
  return parts;
}

std::optional<long> parseInteger(const std::string & text)
{
  try {
    std::size_t consumed = 0;
    const long value = std::stol(text, &consumed, 10);
    if (consumed != text.size()) {
      return std::nullopt;
    }
    return value;
  } catch (const std::exception &) {
    return std::nullopt;
  }
}

bool parseUnified(
  const std::string & table_string,
  BtTaskTableModel & model,
  std::string & error)
{
  model.tasks.clear();
  model.warnings.clear();
  std::stringstream stream(table_string);
  std::string entry_text;
  while (std::getline(stream, entry_text, ';')) {
    entry_text = trim(entry_text);
    if (entry_text.empty()) {
      continue;
    }
    const auto parts = splitAndTrim(entry_text, ',');
    if (parts.size() != 6U && parts.size() != 7U && parts.size() != 8U) {
      error =
        "bt_task_table 条目 '" + entry_text +
        "' 不是 6、7 或 8 列任务格式；推荐使用 8 列 ACTION,NAME,GOAL_ID,START_NODE_ID,END_NODE_ID,PASSAGEWAY_INDEX,SHELF_SIDE,LAYER_INDEX";
      return false;
    }
    const auto goal_id = parseInteger(parts[2]);
    const bool has_explicit_end_node = parts.size() == 8U;
    const bool legacy_seven_columns = parts.size() == 7U;
    const auto start_node_id = has_explicit_end_node ? parseInteger(parts[3]) :
      (legacy_seven_columns ? parseInteger(parts[3]) : goal_id);
    const auto end_node_id = has_explicit_end_node ? parseInteger(parts[4]) :
      (legacy_seven_columns ? parseInteger(parts[3]) : goal_id);
    const auto passageway_index = parseInteger(
      has_explicit_end_node ? parts[5] : (legacy_seven_columns ? parts[4] : parts[3]));
    const auto shelf_side = parseInteger(
      has_explicit_end_node ? parts[6] : (legacy_seven_columns ? parts[5] : parts[4]));
    const auto layer_index = parseInteger(
      has_explicit_end_node ? parts[7] : (legacy_seven_columns ? parts[6] : parts[5]));
    if (!goal_id || !start_node_id || !end_node_id || !passageway_index || !shelf_side || !layer_index) {
      error = "bt_task_table 条目 '" + entry_text + "' 中存在非法整数";
      return false;
    }
    BtTaskModel task;
    task.enabled = true;
    task.order = static_cast<int>(model.tasks.size() + 1);
    task.action = parts[0];
    task.waypoint = parts[1];
    task.goal_id = static_cast<int16_t>(*goal_id);
    task.start_node_id = static_cast<int16_t>(*start_node_id);
    task.end_node_id = static_cast<int16_t>(*end_node_id);
    task.passageway_index = static_cast<int>(*passageway_index);
    task.shelf_side = static_cast<int>(*shelf_side);
    task.layer_index = static_cast<int>(*layer_index);
    task.end_node_id_missing = legacy_seven_columns;
    if (task.end_node_id_missing) {
      model.warnings.push_back(
        "任务 '" + task.waypoint + "' 缺少 END_NODE_ID，已暂用 START_NODE_ID，请核对终点节点");
    }
    if (task.action == "PICK" && (task.start_node_id <= 0 || task.end_node_id <= 0)) {
      error = "PICK 任务 '" + task.waypoint + "' 必须配置正数 START_NODE_ID 和 END_NODE_ID";
      return false;
    }
    model.tasks.push_back(task);
  }
  model.normalizeOrder();
  return !model.tasks.empty();
}

bool parseLegacy(
  const std::string & route_table,
  const std::string & waypoint_table,
  BtTaskTableModel & model,
  std::string & error)
{
  model.tasks.clear();
  std::unordered_map<std::string, int16_t> goal_ids_by_name;

  std::stringstream route_stream(route_table);
  std::string entry_text;
  while (std::getline(route_stream, entry_text, ';')) {
    entry_text = trim(entry_text);
    if (entry_text.empty()) {
      continue;
    }
    const auto parts = splitAndTrim(entry_text, ',');
    if (parts.size() != 2U) {
      error = "旧 bt_route_node_table 条目格式错误: " + entry_text;
      return false;
    }
    const auto goal_id = parseInteger(parts[1]);
    if (!goal_id) {
      error = "旧 bt_route_node_table 中 GOAL_ID 非法: " + entry_text;
      return false;
    }
    goal_ids_by_name[parts[0]] = static_cast<int16_t>(*goal_id);
  }

  std::stringstream waypoint_stream(waypoint_table);
  while (std::getline(waypoint_stream, entry_text, ';')) {
    entry_text = trim(entry_text);
    if (entry_text.empty()) {
      continue;
    }
    const auto parts = splitAndTrim(entry_text, ',');
    if (parts.size() != 5U) {
      error = "旧 bt_waypoint_table 条目格式错误: " + entry_text;
      return false;
    }
    const auto passageway_index = parseInteger(parts[2]);
    const auto shelf_side = parseInteger(parts[3]);
    const auto layer_index = parseInteger(parts[4]);
    if (!passageway_index || !shelf_side || !layer_index) {
      error = "旧 bt_waypoint_table 中整数列非法: " + entry_text;
      return false;
    }
    BtTaskModel task;
    task.enabled = true;
    task.order = static_cast<int>(model.tasks.size() + 1);
    task.action = parts[0];
    task.waypoint = parts[1];
    task.goal_id = goal_ids_by_name.count(parts[1]) > 0 ? goal_ids_by_name[parts[1]] : 0;
    task.passageway_index = static_cast<int>(*passageway_index);
    task.shelf_side = static_cast<int>(*shelf_side);
    task.layer_index = static_cast<int>(*layer_index);
    model.tasks.push_back(task);
  }

  model.normalizeOrder();
  return !model.tasks.empty();
}

std::string encodeMultilineTable(const BtTaskTableModel & model)
{
  std::ostringstream stream;
  bool first = true;
  for (const auto & task : model.tasks) {
    if (!task.enabled) {
      continue;
    }
    if (!first) {
      stream << '\n';
    }
    first = false;
    stream
      << task.action << ','
      << task.waypoint << ','
      << task.goal_id << ','
      << task.start_node_id << ','
      << task.end_node_id << ','
      << task.passageway_index << ','
      << task.shelf_side << ','
      << task.layer_index << ';';
  }
  return stream.str();
}

}  // namespace

bool BtTaskTableCodec::decodeTableString(
  const std::string & table_string,
  BtTaskTableModel & model,
  std::string & error) const
{
  return parseUnified(table_string, model, error);
}

std::string BtTaskTableCodec::encodeTableString(const BtTaskTableModel & model) const
{
  return encodeMultilineTable(model);
}

bool BtTaskTableCodec::loadFromYaml(
  const std::string & filepath,
  BtTaskTableModel & model,
  std::string & error) const
{
  try {
    const auto root = YAML::LoadFile(filepath);
    const auto params = root["picker_bt_main"]["ros__parameters"];
    if (!params) {
      error = "未找到 picker_bt_main.ros__parameters";
      return false;
    }

    const auto bt_task_table = params["bt_task_table"];
    if (bt_task_table && !trim(bt_task_table.as<std::string>()).empty()) {
      return parseUnified(bt_task_table.as<std::string>(), model, error);
    }

    const std::string waypoint_table =
      params["bt_waypoint_table"] ? params["bt_waypoint_table"].as<std::string>() : "";
    const std::string route_table =
      params["bt_route_node_table"] ? params["bt_route_node_table"].as<std::string>() : "";
    return parseLegacy(route_table, waypoint_table, model, error);
  } catch (const std::exception & ex) {
    error = std::string("加载 task_waypoints.yaml 失败：") + ex.what();
    return false;
  }
}

bool BtTaskTableCodec::saveToYaml(
  const BtTaskTableModel & model,
  const std::string & filepath,
  std::string & error) const
{
  try {
    YAML::Emitter emitter;
    emitter << YAML::BeginMap;
    emitter << YAML::Key << "picker_bt_main" << YAML::Value << YAML::BeginMap;
    emitter << YAML::Key << "ros__parameters" << YAML::Value << YAML::BeginMap;
    emitter << YAML::Key << "bt_task_table" << YAML::Literal << encodeMultilineTable(model);
    emitter << YAML::Key << "bt_waypoint_table" << YAML::Value << "";
    emitter << YAML::Key << "bt_route_node_table" << YAML::Value << "";
    emitter << YAML::EndMap;
    emitter << YAML::EndMap;
    emitter << YAML::EndMap;

    std::ofstream output(filepath, std::ios::out | std::ios::trunc);
    if (!output.is_open()) {
      error = "无法写入文件: " + filepath;
      return false;
    }
    output << emitter.c_str();
    return true;
  } catch (const std::exception & ex) {
    error = std::string("保存 task_waypoints.yaml 失败：") + ex.what();
    return false;
  }
}

}  // namespace picker_studio
