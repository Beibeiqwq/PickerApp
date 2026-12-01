#include "picker_studio/service/import_service.hpp"

#include <yaml-cpp/yaml.h>

namespace picker_studio
{

namespace
{

template<typename T>
T getScalar(const YAML::Node & node, const std::string & key, const T & default_value)
{
  if (!node || !node[key]) {
    return default_value;
  }
  try {
    return node[key].as<T>();
  } catch (const std::exception &) {
    return default_value;
  }
}

}  // namespace

bool ImportService::loadLayoutFile(
  const std::string & filepath,
  WarehouseLayout & layout,
  std::string & error) const
{
  return warehouse_layout_codec_.loadFromFile(filepath, layout, error);
}

bool ImportService::importLegacy(
  const ImportPaths & paths,
  WarehouseLayout & layout,
  std::string & error) const
{
  layout = makeDefaultWarehouseLayout();

  if (!paths.pconfig_private_file.empty() &&
    !pconfig_private_codec_.loadFromFile(paths.pconfig_private_file, layout, error))
  {
    return false;
  }

  if (!paths.roadnet_file.empty() &&
    !route_graph_codec_.loadFromFile(paths.roadnet_file, layout.route_graph, error))
  {
    return false;
  }

  if (!paths.bt_task_yaml_file.empty()) {
    if (!bt_task_codec_.loadFromYaml(paths.bt_task_yaml_file, layout.bt_task_table, error)) {
      return false;
    }
  }

  if (layout.bt_task_table.tasks.empty()) {
    layout.bt_task_table = bt_task_generation_service_.generate(layout);
  }

  for (const auto & task : layout.bt_task_table.tasks) {
    auto * node = layout.route_graph.findNodeById(static_cast<uint16_t>(task.goal_id));
    if (!node) {
      continue;
    }
    if (node->name.empty()) {
      node->name = task.waypoint;
    }
    if (node->task_action.empty()) {
      node->task_action = task.action;
    }
    if (node->passageway_index == 0) {
      node->passageway_index = task.passageway_index;
    }
    if (node->shelf_side == 0) {
      node->shelf_side = task.shelf_side;
    }
    if (node->layer_index == 0) {
      node->layer_index = task.layer_index;
    }
  }

  if (!paths.rfid_recovery_file.empty()) {
    std::vector<RfidTagModel> rfid_tags;
    std::string rfid_error;
    if (loadRfidRecoveryFile(paths.rfid_recovery_file, layout.route_graph, rfid_tags, rfid_error)) {
      layout.rfid_tags = rfid_tags;
    }
  }

  layout.syncPassagewayCount();
  return true;
}

bool ImportService::loadRfidRecoveryFile(
  const std::string & filepath,
  const RouteGraphModel & route_graph,
  std::vector<RfidTagModel> & tags,
  std::string & error) const
{
  try {
    const auto root = YAML::LoadFile(filepath);
    const auto poses = root["rfid_recovery_poses"];
    if (!poses || !poses.IsMap()) {
      error = "未找到 rfid_recovery_poses";
      return false;
    }

    tags.clear();
    for (const auto & tag_node : poses) {
      const auto rfid_id = tag_node.first.as<std::string>();
      const auto sides = tag_node.second;
      for (const std::string side : {"left", "right"}) {
        const auto pose = sides[side];
        if (!pose || !pose.IsMap()) {
          continue;
        }
        if (!getScalar<bool>(pose, "pose_valid", true)) {
          continue;
        }

        RfidTagModel tag;
        tag.name = getScalar<std::string>(pose, "name", "");
        if (tag.name.empty()) {
          tag.name = "RFID_" + std::to_string(tags.size() + 1U);
        }
        tag.rfid_id = rfid_id;
        tag.side = side;
        tag.x = getScalar<double>(pose, "x", 0.0);
        tag.y = getScalar<double>(pose, "y", 0.0);
        tag.route_node_id = getScalar<int>(pose, "route_node_id", -1);
        tag.route_edge_id = getScalar<int>(pose, "edge_id", -1);
        tag.direction = normalizeRfidDirection(getScalar<std::string>(pose, "direction", "auto"));
        if (tag.route_node_id >= 0) {
          if (const auto * route_node = route_graph.findNodeById(
              static_cast<uint16_t>(tag.route_node_id)))
          {
            tag.x = route_node->x;
            tag.y = route_node->y;
            tag.passageway_index = route_node->passageway_index;
          }
        }
        if (tag.route_edge_id >= 0) {
          if (const auto * route_edge = route_graph.findEdgeById(
              static_cast<uint16_t>(tag.route_edge_id)))
          {
            if (const auto * start = route_graph.findNodeById(route_edge->start_node_id)) {
              tag.passageway_index = start->passageway_index;
            }
          }
        }
        tags.push_back(tag);
      }
    }
    return true;
  } catch (const std::exception & ex) {
    error = std::string("加载 rfid_recovery_poses.yaml 失败: ") + ex.what();
    return false;
  }
}

}  // namespace picker_studio
