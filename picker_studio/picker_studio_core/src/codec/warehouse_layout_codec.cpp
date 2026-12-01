#include "picker_studio/codec/warehouse_layout_codec.hpp"

#include <fstream>

#include <yaml-cpp/yaml.h>

namespace picker_studio
{

namespace
{

template<typename T>
T getScalar(const YAML::Node & node, const char * key, const T & default_value)
{
  const auto child = node[key];
  return child ? child.as<T>() : default_value;
}

std::array<int, 3> readIntArray3(const YAML::Node & node)
{
  std::array<int, 3> values{{0, 0, 0}};
  if (!node || !node.IsSequence()) {
    return values;
  }
  for (std::size_t i = 0; i < values.size() && i < node.size(); ++i) {
    values[i] = node[i].as<int>();
  }
  return values;
}

void emitIntArray3(YAML::Emitter & emitter, const std::array<int, 3> & values)
{
  emitter << YAML::Flow << YAML::BeginSeq;
  for (const auto value : values) {
    emitter << value;
  }
  emitter << YAML::EndSeq;
}

ShelfModel readShelf(const YAML::Node & node)
{
  ShelfModel shelf;
  shelf.enabled = getScalar<bool>(node, "enabled", false);
  shelf.layer_count = getScalar<int>(node, "layer_count", 0);
  shelf.layer_heights = readIntArray3(node["layer_heights"]);
  shelf.food_trough_heights = readIntArray3(node["food_trough_heights"]);
  shelf.near_depths = readIntArray3(node["near_depths"]);
  return shelf;
}

void emitShelf(YAML::Emitter & emitter, const ShelfModel & shelf)
{
  emitter << YAML::BeginMap;
  emitter << YAML::Key << "enabled" << YAML::Value << shelf.enabled;
  emitter << YAML::Key << "layer_count" << YAML::Value << shelf.layer_count;
  emitter << YAML::Key << "layer_heights" << YAML::Value;
  emitIntArray3(emitter, shelf.layer_heights);
  emitter << YAML::Key << "food_trough_heights" << YAML::Value;
  emitIntArray3(emitter, shelf.food_trough_heights);
  emitter << YAML::Key << "near_depths" << YAML::Value;
  emitIntArray3(emitter, shelf.near_depths);
  emitter << YAML::EndMap;
}

}  // namespace

bool WarehouseLayoutCodec::loadFromFile(
  const std::string & filepath,
  WarehouseLayout & layout,
  std::string & error) const
{
  try {
    const YAML::Node root = YAML::LoadFile(filepath);
    layout = makeDefaultWarehouseLayout();

    const auto warehouse_node = root["warehouse"];
    if (warehouse_node) {
      layout.warehouse.map_frame = getScalar<std::string>(warehouse_node, "map_frame", "map");
      layout.warehouse.passageway_count = getScalar<int>(warehouse_node, "passageway_count", 1);
      layout.warehouse.passageway_yaw = getScalar<double>(warehouse_node, "passageway_yaw", 0.0);
      layout.ensurePassagewayCount(layout.warehouse.passageway_count);
    }

    const auto passageways_node = root["passageways"];
    if (passageways_node && passageways_node.IsSequence()) {
      layout.passageways.clear();
      for (const auto & passageway_node : passageways_node) {
        PassagewayModel passageway;
        passageway.index = getScalar<int>(passageway_node, "index", static_cast<int>(layout.passageways.size() + 1));
        passageway.width = getScalar<int>(passageway_node, "width", 1000);
        passageway.left_shelf = readShelf(passageway_node["left_shelf"]);
        passageway.right_shelf = readShelf(passageway_node["right_shelf"]);
        normalizePassageway(passageway);
        layout.passageways.push_back(passageway);
      }
      layout.warehouse.passageway_count = static_cast<int>(layout.passageways.size());
    }

    const auto route_graph_node = root["route_graph"];
    layout.route_graph.nodes.clear();
    layout.route_graph.edges.clear();
    if (route_graph_node) {
      const auto nodes_node = route_graph_node["nodes"];
      if (nodes_node && nodes_node.IsSequence()) {
        for (const auto & node : nodes_node) {
          RouteNodeModel route_node;
          route_node.id = node["id"].as<uint16_t>();
          route_node.name = getScalar<std::string>(node, "name", "");
          route_node.x = getScalar<double>(node, "x", 0.0);
          route_node.y = getScalar<double>(node, "y", 0.0);
          route_node.passageway_index = getScalar<int>(node, "passageway_index", 0);
          route_node.is_public_point = getScalar<bool>(node, "is_public_point", false);
          route_node.borrow_stage_targets =
            getScalar<std::string>(node, "borrow_stage_targets", "");
          route_node.task_action = getScalar<std::string>(node, "task_action", "");
          route_node.shelf_side = getScalar<int>(node, "shelf_side", 0);
          route_node.layer_index = getScalar<int>(node, "layer_index", 0);
          layout.route_graph.nodes.push_back(route_node);
        }
      }

      const auto edges_node = route_graph_node["edges"];
      if (edges_node && edges_node.IsSequence()) {
        for (const auto & node : edges_node) {
          RouteEdgeModel edge;
          edge.id = node["id"].as<uint16_t>();
          edge.start_node_id = node["start_node_id"].as<uint16_t>();
          edge.end_node_id = node["end_node_id"].as<uint16_t>();
          edge.forward_entry_only = getScalar<bool>(node, "forward_entry_only", false);
          layout.route_graph.edges.push_back(edge);
        }
      }
    }

    layout.bt_task_table.tasks.clear();
    const auto bt_tasks_node = root["bt_tasks"];
    if (bt_tasks_node && bt_tasks_node.IsSequence()) {
      for (const auto & node : bt_tasks_node) {
        BtTaskModel task;
        task.enabled = getScalar<bool>(node, "enabled", true);
        task.order = getScalar<int>(node, "order", static_cast<int>(layout.bt_task_table.tasks.size() + 1));
        task.action = getScalar<std::string>(node, "action", "TRANSIT");
        task.waypoint = getScalar<std::string>(node, "waypoint", "");
        task.goal_id = getScalar<int>(node, "goal_id", 0);
        task.start_node_id = getScalar<int>(node, "start_node_id", task.goal_id);
        task.end_node_id = getScalar<int>(node, "end_node_id", task.goal_id);
        task.passageway_index = getScalar<int>(node, "passageway_index", 0);
        task.shelf_side = getScalar<int>(node, "shelf_side", 0);
        task.layer_index = getScalar<int>(node, "layer_index", 0);
        layout.bt_task_table.tasks.push_back(task);
      }
      layout.bt_task_table.normalizeOrder();
    }

    layout.rfid_tags.clear();
    const auto rfid_tags_node = root["rfid_tags"];
    if (rfid_tags_node && rfid_tags_node.IsSequence()) {
      for (const auto & node : rfid_tags_node) {
        RfidTagModel tag;
        tag.name = getScalar<std::string>(node, "name", "");
        tag.rfid_id = getScalar<std::string>(node, "rfid_id", "");
        tag.side = node["side"] ? normalizeRfidSide(node["side"].as<std::string>()) : "";
        tag.x = getScalar<double>(node, "x", 0.0);
        tag.y = getScalar<double>(node, "y", 0.0);
        tag.route_node_id = getScalar<int>(node, "route_node_id", -1);
        tag.route_edge_id = getScalar<int>(node, "route_edge_id", -1);
        tag.direction = normalizeRfidDirection(getScalar<std::string>(node, "direction", "auto"));
        tag.passageway_index = getScalar<int>(node, "passageway_index", 0);
        if (tag.route_node_id >= 0) {
          if (const auto * route_node = layout.route_graph.findNodeById(
              static_cast<uint16_t>(tag.route_node_id)))
          {
            tag.x = route_node->x;
            tag.y = route_node->y;
            tag.passageway_index = route_node->passageway_index;
          }
        }
        if (tag.side.empty()) {
          const auto * route_edge = tag.route_edge_id >= 0 ?
            layout.route_graph.findEdgeById(static_cast<uint16_t>(tag.route_edge_id)) : nullptr;
          if (route_edge != nullptr) {
            const auto * route_node = layout.route_graph.findNodeById(route_edge->start_node_id);
            tag.side = route_node != nullptr ?
              defaultRfidSideForShelfSide(route_node->shelf_side) : "left";
          } else if (const auto * route_node = layout.route_graph.findNodeById(
              static_cast<uint16_t>(getScalar<int>(node, "route_node_id", 0))))
          {
            tag.side = defaultRfidSideForShelfSide(route_node->shelf_side);
          } else {
            tag.side = "left";
          }
        }
        layout.rfid_tags.push_back(tag);
      }
    }

    layout.syncPassagewayCount();
    return true;
  } catch (const std::exception & ex) {
    error = std::string("加载 warehouse_layout.yaml 失败：") + ex.what();
    return false;
  }
}

bool WarehouseLayoutCodec::saveToFile(
  const WarehouseLayout & layout,
  const std::string & filepath,
  std::string & error) const
{
  try {
    YAML::Emitter emitter;
    emitter << YAML::BeginMap;

    emitter << YAML::Key << "warehouse" << YAML::Value << YAML::BeginMap;
    emitter << YAML::Key << "map_frame" << YAML::Value << layout.warehouse.map_frame;
    emitter << YAML::Key << "passageway_count" << YAML::Value << layout.warehouse.passageway_count;
    emitter << YAML::Key << "passageway_yaw" << YAML::Value << layout.warehouse.passageway_yaw;
    emitter << YAML::EndMap;

    emitter << YAML::Key << "passageways" << YAML::Value << YAML::BeginSeq;
    for (const auto & passageway : layout.passageways) {
      emitter << YAML::BeginMap;
      emitter << YAML::Key << "index" << YAML::Value << passageway.index;
      emitter << YAML::Key << "width" << YAML::Value << passageway.width;
      emitter << YAML::Key << "left_shelf" << YAML::Value;
      emitShelf(emitter, passageway.left_shelf);
      emitter << YAML::Key << "right_shelf" << YAML::Value;
      emitShelf(emitter, passageway.right_shelf);
      emitter << YAML::EndMap;
    }
    emitter << YAML::EndSeq;

    emitter << YAML::Key << "route_graph" << YAML::Value << YAML::BeginMap;
    emitter << YAML::Key << "nodes" << YAML::Value << YAML::BeginSeq;
    for (const auto & node : layout.route_graph.nodes) {
      emitter << YAML::BeginMap;
      emitter << YAML::Key << "id" << YAML::Value << node.id;
      emitter << YAML::Key << "name" << YAML::Value << node.name;
      emitter << YAML::Key << "x" << YAML::Value << node.x;
      emitter << YAML::Key << "y" << YAML::Value << node.y;
      emitter << YAML::Key << "passageway_index" << YAML::Value << node.passageway_index;
      emitter << YAML::Key << "is_public_point" << YAML::Value << node.is_public_point;
      emitter << YAML::Key << "borrow_stage_targets" << YAML::Value << node.borrow_stage_targets;
      emitter << YAML::Key << "task_action" << YAML::Value << node.task_action;
      emitter << YAML::Key << "shelf_side" << YAML::Value << node.shelf_side;
      emitter << YAML::Key << "layer_index" << YAML::Value << node.layer_index;
      emitter << YAML::EndMap;
    }
    emitter << YAML::EndSeq;
    emitter << YAML::Key << "edges" << YAML::Value << YAML::BeginSeq;
    for (const auto & edge : layout.route_graph.edges) {
      emitter << YAML::BeginMap;
      emitter << YAML::Key << "id" << YAML::Value << edge.id;
      emitter << YAML::Key << "start_node_id" << YAML::Value << edge.start_node_id;
      emitter << YAML::Key << "end_node_id" << YAML::Value << edge.end_node_id;
      emitter << YAML::Key << "forward_entry_only" << YAML::Value << edge.forward_entry_only;
      emitter << YAML::EndMap;
    }
    emitter << YAML::EndSeq;
    emitter << YAML::EndMap;

    emitter << YAML::Key << "bt_tasks" << YAML::Value << YAML::BeginSeq;
    for (const auto & task : layout.bt_task_table.tasks) {
      emitter << YAML::BeginMap;
      emitter << YAML::Key << "enabled" << YAML::Value << task.enabled;
      emitter << YAML::Key << "order" << YAML::Value << task.order;
      emitter << YAML::Key << "action" << YAML::Value << task.action;
      emitter << YAML::Key << "waypoint" << YAML::Value << task.waypoint;
      emitter << YAML::Key << "goal_id" << YAML::Value << task.goal_id;
      emitter << YAML::Key << "start_node_id" << YAML::Value << task.start_node_id;
      emitter << YAML::Key << "end_node_id" << YAML::Value << task.end_node_id;
      emitter << YAML::Key << "passageway_index" << YAML::Value << task.passageway_index;
      emitter << YAML::Key << "shelf_side" << YAML::Value << task.shelf_side;
      emitter << YAML::Key << "layer_index" << YAML::Value << task.layer_index;
      emitter << YAML::EndMap;
    }
    emitter << YAML::EndSeq;

    emitter << YAML::Key << "rfid_tags" << YAML::Value << YAML::BeginSeq;
    for (const auto & tag : layout.rfid_tags) {
      emitter << YAML::BeginMap;
      emitter << YAML::Key << "name" << YAML::Value << tag.name;
      emitter << YAML::Key << "rfid_id" << YAML::Value << tag.rfid_id;
      emitter << YAML::Key << "side" << YAML::Value << normalizeRfidSide(tag.side);
      emitter << YAML::Key << "x" << YAML::Value << tag.x;
      emitter << YAML::Key << "y" << YAML::Value << tag.y;
      emitter << YAML::Key << "route_node_id" << YAML::Value << tag.route_node_id;
      emitter << YAML::Key << "route_edge_id" << YAML::Value << tag.route_edge_id;
      emitter << YAML::Key << "direction" << YAML::Value << normalizeRfidDirection(tag.direction);
      emitter << YAML::Key << "passageway_index" << YAML::Value << tag.passageway_index;
      emitter << YAML::EndMap;
    }
    emitter << YAML::EndSeq;

    emitter << YAML::EndMap;

    std::ofstream output(filepath, std::ios::out | std::ios::trunc);
    if (!output.is_open()) {
      error = "无法写入文件: " + filepath;
      return false;
    }
    output << emitter.c_str();
    return true;
  } catch (const std::exception & ex) {
    error = std::string("保存 warehouse_layout.yaml 失败：") + ex.what();
    return false;
  }
}

}  // namespace picker_studio
