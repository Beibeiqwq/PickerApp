#include "picker_studio/validator/warehouse_layout_validator.hpp"

#include <unordered_set>

namespace picker_studio
{

std::vector<std::string> WarehouseLayoutValidator::validate(const WarehouseLayout & layout) const
{
  std::vector<std::string> messages;

  if (layout.warehouse.passageway_count != static_cast<int>(layout.passageways.size())) {
    messages.push_back("仓库通道数与通道配置条目数量不一致");
  }

  std::unordered_set<uint16_t> node_ids;
  std::unordered_set<std::string> node_names;
  for (const auto & node : layout.route_graph.nodes) {
    if (!node_ids.insert(node.id).second) {
      messages.push_back("存在重复的路网点 ID");
    }
    if (!node.name.empty() && !node_names.insert(node.name).second) {
      messages.push_back("存在重复的路网点名称: " + node.name);
    }
  }

  std::unordered_set<uint16_t> edge_ids;
  for (const auto & edge : layout.route_graph.edges) {
    if (!edge_ids.insert(edge.id).second) {
      messages.push_back("存在重复的路网边 ID");
    }
    if (layout.route_graph.findNodeById(edge.start_node_id) == nullptr ||
      layout.route_graph.findNodeById(edge.end_node_id) == nullptr)
    {
      messages.push_back("存在引用非法端点的路网边");
    }
  }

  std::unordered_set<std::string> rfid_names;
  std::unordered_set<std::string> rfid_ids;
  for (const auto & tag : layout.rfid_tags) {
    if (!tag.name.empty() && !rfid_names.insert(tag.name).second) {
      messages.push_back("存在重复的 RFID 标签名称: " + tag.name);
    }
    if (!tag.rfid_id.empty() && !rfid_ids.insert(tag.rfid_id).second) {
      messages.push_back("存在重复的 RFID ID: " + tag.rfid_id);
    }
  }

  auto bt_messages = bt_task_validator_.validate(layout);
  messages.insert(messages.end(), bt_messages.begin(), bt_messages.end());

  auto rfid_messages = rfid_binding_validator_.validate(layout);
  messages.insert(messages.end(), rfid_messages.begin(), rfid_messages.end());

  return messages;
}

}  // namespace picker_studio
