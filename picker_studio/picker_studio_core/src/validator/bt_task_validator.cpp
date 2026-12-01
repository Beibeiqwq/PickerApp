#include "picker_studio/validator/bt_task_validator.hpp"

#include <sstream>

namespace picker_studio
{

std::vector<std::string> BtTaskValidator::validate(const WarehouseLayout & layout) const
{
  std::vector<std::string> messages;
  for (const auto & task : layout.bt_task_table.tasks) {
    if (!task.enabled) {
      continue;
    }
    if (task.waypoint.empty()) {
      messages.push_back("存在启用中的 BT 任务缺少 waypoint 名称");
      continue;
    }
    const bool goal_optional =
      task.action == "DUMP" || task.action == "CHARGE" || task.action == "WAIT";
    if (!goal_optional && task.goal_id <= 0) {
      messages.push_back("BT 任务 '" + task.waypoint + "' 缺少合法 GOAL_ID");
    }
    if (task.action == "PICK") {
      if (task.start_node_id <= 0 || task.end_node_id <= 0) {
        messages.push_back("PICK 任务 '" + task.waypoint + "' 缺少合法抓取起止点");
      }
      if (task.start_node_id > 0 &&
        layout.route_graph.findNodeById(static_cast<uint16_t>(task.start_node_id)) == nullptr)
      {
        messages.push_back("PICK 任务 '" + task.waypoint + "' 引用了不存在的起始路网点");
      }
      if (task.end_node_id > 0 &&
        layout.route_graph.findNodeById(static_cast<uint16_t>(task.end_node_id)) == nullptr)
      {
        messages.push_back("PICK 任务 '" + task.waypoint + "' 引用了不存在的终止路网点");
      }
    }
    if (task.goal_id > 0 &&
      layout.route_graph.findNodeById(static_cast<uint16_t>(task.goal_id)) == nullptr)
    {
      messages.push_back("BT 任务 '" + task.waypoint + "' 引用了不存在的路网点 ID");
    }

    if (task.action == "PICK") {
      if (task.passageway_index <= 0) {
        messages.push_back("PICK 任务 '" + task.waypoint + "' 缺少有效通道号");
      }
      if (task.shelf_side != 1 && task.shelf_side != 2 && task.shelf_side != 3) {
        messages.push_back("PICK 任务 '" + task.waypoint + "' 的货架侧必须为 1、2 或 3");
      }
      if (task.layer_index < 1 || task.layer_index > 3) {
        messages.push_back("PICK 任务 '" + task.waypoint + "' 的层号必须在 1~3 之间");
      }

      const auto * passageway = layout.findPassageway(task.passageway_index);
      if (!passageway) {
        messages.push_back("PICK 任务 '" + task.waypoint + "' 引用了不存在的通道");
      } else {
        const auto left_selected = task.shelf_side == 1 || task.shelf_side == 3;
        const auto right_selected = task.shelf_side == 2 || task.shelf_side == 3;
        if (left_selected) {
          if (!passageway->left_shelf.enabled) {
            messages.push_back("PICK 任务 '" + task.waypoint + "' 引用了未启用的左侧货架");
          }
          if (task.layer_index > passageway->left_shelf.layer_count) {
            messages.push_back("PICK 任务 '" + task.waypoint + "' 的层号超过了左侧货架层数");
          }
        }
        if (right_selected) {
          if (!passageway->right_shelf.enabled) {
            messages.push_back("PICK 任务 '" + task.waypoint + "' 引用了未启用的右侧货架");
          }
          if (task.layer_index > passageway->right_shelf.layer_count) {
            messages.push_back("PICK 任务 '" + task.waypoint + "' 的层号超过了右侧货架层数");
          }
        }
      }
    } else {
      if (task.shelf_side != 0 || task.layer_index != 0) {
        messages.push_back("非 PICK 任务 '" + task.waypoint + "' 应将货架侧和层号置为 0");
      }
    }
  }
  return messages;
}

}  // namespace picker_studio
