#include "picker_studio/service/bt_task_generation_service.hpp"

#include <algorithm>

namespace picker_studio
{

BtTaskTableModel BtTaskGenerationService::generate(const WarehouseLayout & layout) const
{
  struct Candidate
  {
    int sort_group{0};
    int passageway_index{0};
    uint16_t node_id{0};
    BtTaskModel task;
  };

  std::vector<Candidate> candidates;
  for (const auto & node : layout.route_graph.nodes) {
    std::string action = node.task_action;
    if (action.empty() && node.passageway_index > 0 && node.shelf_side > 0 && node.layer_index > 0) {
      action = "PICK";
    }
    if (action.empty()) {
      continue;
    }

    BtTaskModel task;
    task.enabled = true;
    task.action = action;
    task.waypoint = !node.name.empty() ? node.name : ("Node_" + std::to_string(node.id));
    task.goal_id = static_cast<int16_t>(node.id);
    task.start_node_id = static_cast<int16_t>(node.id);
    task.end_node_id = static_cast<int16_t>(node.id);
    task.passageway_index = node.passageway_index;
    task.shelf_side = action == "PICK" ? node.shelf_side : 0;
    task.layer_index = action == "PICK" ? node.layer_index : 0;

    Candidate candidate;
    candidate.sort_group = node.passageway_index > 0 ? 0 : 1;
    candidate.passageway_index = node.passageway_index;
    candidate.node_id = node.id;
    candidate.task = task;
    candidates.push_back(candidate);
  }

  std::sort(candidates.begin(), candidates.end(), [](const Candidate & lhs, const Candidate & rhs) {
    if (lhs.sort_group != rhs.sort_group) {
      return lhs.sort_group < rhs.sort_group;
    }
    if (lhs.passageway_index != rhs.passageway_index) {
      return lhs.passageway_index < rhs.passageway_index;
    }
    return lhs.node_id < rhs.node_id;
  });

  BtTaskTableModel model;
  for (std::size_t i = 0; i < candidates.size(); ++i) {
    auto task = candidates[i].task;
    task.order = static_cast<int>(i + 1);
    model.tasks.push_back(task);
  }
  return model;
}

}  // namespace picker_studio
