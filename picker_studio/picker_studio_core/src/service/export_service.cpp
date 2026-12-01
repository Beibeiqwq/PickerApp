#include "picker_studio/service/export_service.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <system_error>

#include <yaml-cpp/yaml.h>

#include "picker_studio/service/project_paths.hpp"

namespace picker_studio
{

namespace
{

namespace fs = std::filesystem;

std::string sourceOf(const YAML::Node & node)
{
  if (!node || !node["source"]) {
    return "";
  }
  try {
    return node["source"].as<std::string>();
  } catch (const std::exception &) {
    return "";
  }
}

YAML::Node makeRecoveryPoseNode(
  const std::string & map_frame,
  const RfidTagModel & tag,
  const std::string & side,
  const std::string & zone)
{
  YAML::Node pose;
  pose["pose_valid"] = true;
  pose["frame_id"] = map_frame.empty() ? "map" : map_frame;
  pose["child_frame_id"] = "base_link";
  pose["name"] = tag.name;
  pose["x"] = tag.x;
  pose["y"] = tag.y;
  pose["route_node_id"] = tag.route_node_id;
  pose["edge_id"] = tag.route_edge_id;
  pose["direction"] = normalizeRfidDirection(tag.direction);
  pose["stamp"]["sec"] = 0;
  pose["stamp"]["nanosec"] = 0;
  pose["source"] = "warehouse_editor";
  pose["sample_count"] = 1;
  pose["zone"] = zone.empty() ? "unknown" : zone;
  (void)side;
  return pose;
}

bool saveYamlAtomically(const YAML::Node & root, const std::string & filepath, std::string & error)
{
  const fs::path target(filepath);
  std::error_code ec;
  if (!target.parent_path().empty()) {
    fs::create_directories(target.parent_path(), ec);
    if (ec) {
      error = "创建目录失败: " + target.parent_path().string() + " error=" + ec.message();
      return false;
    }
  }

  const fs::path tmp = target.string() + ".tmp";
  {
    std::ofstream output(tmp, std::ios::out | std::ios::trunc);
    if (!output.is_open()) {
      error = "无法写入临时文件: " + tmp.string();
      return false;
    }
    output << root << '\n';
    if (!output.good()) {
      error = "写入临时文件失败: " + tmp.string();
      return false;
    }
  }

  fs::rename(tmp, target, ec);
  if (ec) {
    error = "重命名文件失败: " + ec.message();
    return false;
  }
  return true;
}

bool isDeletedBinding(
  const std::string & tag_id,
  const std::string & side,
  const std::vector<std::pair<std::string, std::string>> & deleted_bindings)
{
  return std::find(deleted_bindings.begin(), deleted_bindings.end(),
    std::make_pair(tag_id, normalizeRfidSide(side))) != deleted_bindings.end();
}

}  // namespace

bool ExportService::saveLayoutFile(
  const WarehouseLayout & layout,
  const std::string & filepath,
  std::string & error,
  const std::vector<std::pair<std::string, std::string>> & deleted_bindings) const
{
  if (!warehouse_layout_codec_.saveToFile(layout, filepath, error)) {
    return false;
  }
  return exportRfidRecoveryMap(
    layout, ProjectPaths::rfidRecoveryFile().string(), error, deleted_bindings);
}

bool ExportService::exportLegacy(
  const WarehouseLayout & layout,
  const ImportPaths & paths,
  std::string & error,
  const std::vector<std::pair<std::string, std::string>> & deleted_bindings) const
{
  if (!paths.roadnet_file.empty() &&
    !route_graph_codec_.saveToFile(layout.route_graph, paths.roadnet_file, error))
  {
    return false;
  }

  if (!paths.bt_task_yaml_file.empty() &&
    !bt_task_codec_.saveToYaml(layout.bt_task_table, paths.bt_task_yaml_file, error))
  {
    return false;
  }

  if (!paths.pconfig_private_file.empty() &&
    !pconfig_private_codec_.saveToFile(layout, paths.pconfig_private_file, error))
  {
    return false;
  }

  return exportRfidRecoveryMap(
    layout, ProjectPaths::rfidRecoveryFile().string(), error, deleted_bindings);
}

bool ExportService::exportRfidRecoveryMap(
  const WarehouseLayout & layout,
  const std::string & filepath,
  std::string & error,
  const std::vector<std::pair<std::string, std::string>> & deleted_bindings) const
{
  try {
    YAML::Node output;
    output["rfid_recovery_poses"] = YAML::Node(YAML::NodeType::Map);

    const fs::path target(filepath);
    std::error_code ec;
    if (fs::exists(target, ec)) {
      const YAML::Node existing_root = YAML::LoadFile(filepath);
      const YAML::Node existing_poses = existing_root["rfid_recovery_poses"];
      if (existing_poses && existing_poses.IsMap()) {
        for (const auto & tag_node : existing_poses) {
          const std::string tag_id = tag_node.first.as<std::string>();
          for (const std::string side : {"left", "right"}) {
            const YAML::Node side_node = tag_node.second[side];
            if (!side_node) {
              continue;
            }
            if (isDeletedBinding(tag_id, side, deleted_bindings)) {
              continue;
            }
            if (sourceOf(side_node) == "warehouse_editor") {
              continue;
            }
            output["rfid_recovery_poses"][tag_id][side] = side_node;
          }
        }
      }
    }

    for (const auto & input_tag : layout.rfid_tags) {
      if (input_tag.rfid_id.empty()) {
        continue;
      }

      RfidTagModel tag = input_tag;
      if (tag.route_node_id >= 0) {
        const auto * route_node = layout.route_graph.findNodeById(
          static_cast<uint16_t>(tag.route_node_id));
        if (route_node == nullptr) {
          error = "RFID标签 '" + tag.name + "' 绑定的路网点不存在";
          return false;
        }
        tag.x = route_node->x;
        tag.y = route_node->y;
        tag.passageway_index = route_node->passageway_index;
      }
      if (tag.route_edge_id < 0 ||
        !layout.route_graph.yawForEdge(static_cast<uint16_t>(tag.route_edge_id)))
      {
        error = "RFID标签 '" + tag.name + "' 绑定的路网边不存在或端点无效";
        return false;
      }

      const auto * route_edge = layout.route_graph.findEdgeById(
        static_cast<uint16_t>(tag.route_edge_id));
      std::string zone = "edge_" + std::to_string(tag.route_edge_id);
      if (route_edge != nullptr) {
        if (const auto * route_node = layout.route_graph.findNodeById(route_edge->start_node_id)) {
          tag.passageway_index = route_node->passageway_index;
          if (!route_node->name.empty()) {
            zone = route_node->name;
          }
          if (tag.side.empty()) {
            tag.side = defaultRfidSideForShelfSide(route_node->shelf_side);
          }
        }
      }

      const std::string side = normalizeRfidSide(tag.side);
      output["rfid_recovery_poses"][tag.rfid_id][side] =
        makeRecoveryPoseNode(layout.warehouse.map_frame, tag, side, zone);
    }

    return saveYamlAtomically(output, filepath, error);
  } catch (const std::exception & ex) {
    error = std::string("导出 rfid_recovery_poses.yaml 失败: ") + ex.what();
    return false;
  }
}

}  // namespace picker_studio
