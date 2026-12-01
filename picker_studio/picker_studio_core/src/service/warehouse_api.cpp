#include "picker_studio/service/warehouse_api.hpp"

#include <chrono>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

#include "picker_studio/codec/bt_task_table_codec.hpp"
#include "picker_studio/codec/route_graph_geojson_codec.hpp"
#include "picker_studio/model/warehouse_layout_model.hpp"
#include "picker_studio/service/import_service.hpp"

namespace picker_studio
{
namespace
{

namespace fs = std::filesystem;
using Json = nlohmann::json;

constexpr char kTasksRelativePath[] = "config/bt_main/task_waypoints.yaml";
constexpr char kRoadnetRelativePath[] = "config/route_planner/config/roadnet.geojson";

ApiResponse errorResponse(int status, const std::string & message)
{
  return {status, Json{{"success", false}, {"error", message}}};
}

Json taskToJson(const BtTaskModel & task)
{
  return {
    {"enabled", task.enabled}, {"order", task.order}, {"action", task.action},
    {"waypoint", task.waypoint}, {"goal_id", task.goal_id},
    {"start_node_id", task.start_node_id}, {"end_node_id", task.end_node_id},
    {"passageway_index", task.passageway_index}, {"shelf_side", task.shelf_side},
    {"layer_index", task.layer_index}
  };
}

Json layoutToJson(const WarehouseLayout & layout)
{
  Json tasks = Json::array();
  for (const auto & task : layout.bt_task_table.tasks) {
    tasks.push_back(taskToJson(task));
  }
  return {{"tasks", std::move(tasks)}};
}

BtTaskTableModel tasksFromJson(const Json & value)
{
  if (!value.is_array()) {
    throw std::invalid_argument("tasks 必须是数组");
  }
  if (value.empty()) {
    throw std::invalid_argument("tasks 不能为空");
  }
  BtTaskTableModel model;
  for (const auto & item : value) {
    if (!item.is_object()) {
      throw std::invalid_argument("每个任务必须是对象");
    }
    BtTaskModel task;
    task.enabled = item.value("enabled", true);
    task.order = item.value("order", static_cast<int>(model.tasks.size() + 1U));
    task.action = item.at("action").get<std::string>();
    task.waypoint = item.at("waypoint").get<std::string>();
    task.goal_id = item.at("goal_id").get<int16_t>();
    task.start_node_id = item.value("start_node_id", task.goal_id);
    task.end_node_id = item.value("end_node_id", task.start_node_id);
    task.passageway_index = item.value("passageway_index", 0);
    task.shelf_side = item.value("shelf_side", 0);
    task.layer_index = item.value("layer_index", 0);
    model.tasks.push_back(std::move(task));
  }
  model.normalizeOrder();
  return model;
}

Json routeGraphToJson(const RouteGraphModel & graph)  
{
  Json nodes = Json::array();
  for (const auto & node : graph.nodes) {
    nodes.push_back({
      {"id", node.id}, {"name", node.name}, {"x", node.x}, {"y", node.y},
      {"passageway_index", node.passageway_index},
      {"is_public_point", node.is_public_point},
      {"borrow_stage_targets", node.borrow_stage_targets},
      {"task_action", node.task_action}, {"shelf_side", node.shelf_side},
      {"layer_index", node.layer_index}, {"geojson_properties", node.geojson_properties}
    });
  }
  Json edges = Json::array();
  for (const auto & edge : graph.edges) {
    edges.push_back({
      {"id", edge.id}, {"start_node_id", edge.start_node_id},
      {"end_node_id", edge.end_node_id},
      {"forward_entry_only", edge.forward_entry_only},
      {"geometry_type", edge.geojson_geometry_type},
      {"geojson_properties", edge.geojson_properties}
    });
  }
  return {{"nodes", std::move(nodes)}, {"edges", std::move(edges)},
    {"geojson_root", graph.geojson_root}};
}

RouteGraphModel routeGraphFromJson(const Json & value)
{
  if (!value.is_object() || !value.contains("nodes") || !value.at("nodes").is_array() ||
    !value.contains("edges") || !value.at("edges").is_array())
  {
    throw std::invalid_argument("路网必须包含 nodes 和 edges 数组");
  }
  RouteGraphModel graph;
  graph.geojson_root = value.value("geojson_root", Json::object());
  for (const auto & item : value.at("nodes")) {
    RouteNodeModel node;
    node.id = item.at("id").get<uint16_t>();
    node.name = item.value("name", std::string{});
    node.x = item.at("x").get<double>();
    node.y = item.at("y").get<double>();
    node.passageway_index = item.value("passageway_index", 0);
    node.is_public_point = item.value("is_public_point", false);
    node.borrow_stage_targets = item.value("borrow_stage_targets", std::string{});
    node.task_action = item.value("task_action", std::string{});
    node.shelf_side = item.value("shelf_side", 0);
    node.layer_index = item.value("layer_index", 0);
    node.geojson_properties = item.value("geojson_properties", Json::object());
    graph.nodes.push_back(std::move(node));
  }
  for (const auto & item : value.at("edges")) {
    RouteEdgeModel edge;
    edge.id = item.at("id").get<uint16_t>();
    edge.start_node_id = item.at("start_node_id").get<uint16_t>();
    edge.end_node_id = item.at("end_node_id").get<uint16_t>();
    edge.forward_entry_only = item.value("forward_entry_only", false);
    edge.geojson_geometry_type = item.value("geometry_type", std::string("MultiLineString"));
    edge.geojson_properties = item.value("geojson_properties", Json::object());
    graph.edges.push_back(std::move(edge));
  }
  return graph;
}

std::string backupSuffix()
{
  const auto now = std::chrono::system_clock::now();
  const auto time = std::chrono::system_clock::to_time_t(now);
  const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
    now.time_since_epoch()).count() % 1000;
  std::tm local{};
  localtime_r(&time, &local);
  std::ostringstream out;
  out << ".api_backup_" << std::put_time(&local, "%Y%m%d_%H%M%S")
      << '_' << std::setw(3) << std::setfill('0') << milliseconds;
  return out.str();
}

template<typename SaveFunction>
bool saveWithBackup(
  const std::string & target, SaveFunction save, std::string & backup_path, std::string & error)
{
  const fs::path target_path(target);
  const fs::path temporary(target + ".api_tmp");
  const fs::path backup(target + backupSuffix());
  std::error_code ec;
  fs::copy_file(target_path, backup, fs::copy_options::overwrite_existing, ec);
  if (ec) {
    error = "创建配置备份失败: " + ec.message();
    return false;
  }
  backup_path = backup.string();
  if (!save(temporary.string(), error)) {
    fs::remove(temporary, ec);
    return false;
  }
  fs::rename(temporary, target_path, ec);
  if (ec) {
    fs::remove(temporary, ec);
    error = "替换配置文件失败: " + ec.message();
    return false;
  }
  return true;
}

}  // namespace

WarehouseApi::WarehouseApi(std::string workspace_root)
: workspace_root_(std::move(workspace_root))
{
}

const std::string & WarehouseApi::workspaceRoot() const
{
  return workspace_root_;
}

ApiResponse WarehouseApi::handle(
  const std::string & method, const std::string & target, const std::string & body)
{
  try {
    if (target == "/api/v1/health" && method == "GET") {
      return {200, Json{{"success", true}, {"service", "picker_warehouse_api"}}};
    }
    if (target == "/api/v1/tasks" && method == "GET") return getTasks();
    if (target == "/api/v1/tasks" && method == "PUT") return putTasks(Json::parse(body));
    if (target == "/api/v1/roadnet" && method == "GET") return getRoadnet();
    if (target == "/api/v1/roadnet" && method == "PUT") return putRoadnet(Json::parse(body));
    if (target == "/api/v1/validate" && method == "POST") {
      return validate(body.empty() ? Json::object() : Json::parse(body));
    }
    return errorResponse(404, "接口不存在");
  } catch (const Json::exception & ex) {
    return errorResponse(400, std::string("请求 JSON 无效: ") + ex.what());
  } catch (const std::exception & ex) {
    return errorResponse(400, ex.what());
  }
}

bool WarehouseApi::loadLayout(WarehouseLayout & layout, std::string & error) const
{
  ImportPaths paths;
  paths.roadnet_file = (fs::path(workspace_root_) / kRoadnetRelativePath).string();
  paths.bt_task_yaml_file = (fs::path(workspace_root_) / kTasksRelativePath).string();
  const auto pconfig_path = fs::path(workspace_root_) / "config/pconfig_private.cfg";
  if (fs::exists(pconfig_path)) paths.pconfig_private_file = pconfig_path.string();
  ImportService importer;
  return importer.importLegacy(paths, layout, error);
}

ApiResponse WarehouseApi::validateLayout(const WarehouseLayout & layout) const
{
  std::vector<std::string> errors;
  std::unordered_set<uint16_t> node_ids;
  for (const auto & node : layout.route_graph.nodes) {
    if (!node_ids.insert(node.id).second) errors.push_back("存在重复的路网点 ID");
  }
  std::unordered_set<uint16_t> edge_ids;
  for (const auto & edge : layout.route_graph.edges) {
    if (!edge_ids.insert(edge.id).second) errors.push_back("存在重复的路网边 ID");
    if (!layout.route_graph.findNodeById(edge.start_node_id) ||
      !layout.route_graph.findNodeById(edge.end_node_id))
    {
      errors.push_back("路网边引用了不存在的端点");
    }
  }
  for (const auto & task : layout.bt_task_table.tasks) {
    if (!task.enabled) continue;
    if (task.waypoint.empty()) {
      errors.push_back("启用中的任务缺少 waypoint 名称");
      continue;
    }
    const bool goal_optional =
      task.action == "DUMP" || task.action == "CHARGE" || task.action == "WAIT";
    if (task.goal_id <= 0) {
      if (!goal_optional) errors.push_back("任务 '" + task.waypoint + "' 缺少合法 GOAL_ID");
    } else if (!layout.route_graph.findNodeById(static_cast<uint16_t>(task.goal_id))) {
      errors.push_back("任务 '" + task.waypoint + "' 引用了不存在的目标路网点");
    }
    if (task.action == "PICK") {
      if (task.start_node_id <= 0 || task.end_node_id <= 0 ||
        !layout.route_graph.findNodeById(static_cast<uint16_t>(task.start_node_id)) ||
        !layout.route_graph.findNodeById(static_cast<uint16_t>(task.end_node_id)))
      {
        errors.push_back("PICK 任务 '" + task.waypoint + "' 的抓取起止路网点无效");
      }
    }
  }
  Json messages = Json::array();
  for (const auto & message : errors) messages.push_back(message);
  return {errors.empty() ? 200 : 422,
    Json{{"success", errors.empty()}, {"errors", std::move(messages)}}};
}

ApiResponse WarehouseApi::getTasks()
{
  WarehouseLayout layout;
  std::string error;
  if (!loadLayout(layout, error)) return errorResponse(500, error);
  return {200, Json{{"success", true}, {"data", layoutToJson(layout)}}};
}

ApiResponse WarehouseApi::putTasks(const Json & request)
{
  if (!request.is_object() || !request.contains("tasks")) {
    return errorResponse(400, "请求必须包含 tasks 数组");
  }
  WarehouseLayout layout;
  std::string error;
  if (!loadLayout(layout, error)) return errorResponse(500, error);
  layout.bt_task_table = tasksFromJson(request.at("tasks"));
  const auto validation = validateLayout(layout);
  if (validation.status != 200) return validation;

  const auto target = (fs::path(workspace_root_) / kTasksRelativePath).string();
  BtTaskTableCodec codec;
  std::string backup;
  if (!saveWithBackup(target, [&](const std::string & path, std::string & save_error) {
      return codec.saveToYaml(layout.bt_task_table, path, save_error);
    }, backup, error))
  {
    return errorResponse(500, error);
  }
  return {200, Json{{"success", true}, {"saved", target}, {"backup", backup},
    {"restart_required", true}}};
}

ApiResponse WarehouseApi::getRoadnet()
{
  WarehouseLayout layout;
  std::string error;
  if (!loadLayout(layout, error)) return errorResponse(500, error);
  return {200, Json{{"success", true}, {"data", routeGraphToJson(layout.route_graph)}}};
}

ApiResponse WarehouseApi::putRoadnet(const Json & request)
{
  WarehouseLayout layout;
  std::string error;
  if (!loadLayout(layout, error)) return errorResponse(500, error);
  layout.route_graph = routeGraphFromJson(request);
  const auto validation = validateLayout(layout);
  if (validation.status != 200) return validation;

  const auto target = (fs::path(workspace_root_) / kRoadnetRelativePath).string();
  RouteGraphGeoJsonCodec codec;
  std::string backup;
  if (!saveWithBackup(target, [&](const std::string & path, std::string & save_error) {
      return codec.saveToFile(layout.route_graph, path, save_error);
    }, backup, error))
  {
    return errorResponse(500, error);
  }
  return {200, Json{{"success", true}, {"saved", target}, {"backup", backup},
    {"restart_required", true}}};
}

ApiResponse WarehouseApi::validate(const Json & request)
{
  WarehouseLayout layout;
  std::string error;
  if (!loadLayout(layout, error)) return errorResponse(500, error);
  if (request.contains("tasks")) layout.bt_task_table = tasksFromJson(request.at("tasks"));
  if (request.contains("roadnet")) layout.route_graph = routeGraphFromJson(request.at("roadnet"));
  return validateLayout(layout);
}

}  // namespace picker_studio
