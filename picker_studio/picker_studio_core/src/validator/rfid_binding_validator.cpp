#include "picker_studio/validator/rfid_binding_validator.hpp"

namespace picker_studio
{

std::vector<std::string> RfidBindingValidator::validate(const WarehouseLayout & layout) const
{
  std::vector<std::string> messages;
  for (const auto & tag : layout.rfid_tags) {
    if (tag.name.empty()) {
      messages.push_back("存在 RFID 标签缺少名称");
      continue;
    }
    if (tag.rfid_id.empty()) {
      messages.push_back("RFID 标签 '" + tag.name + "' 缺少 RFID ID");
      continue;
    }
    if (normalizeRfidSide(tag.side) != tag.side) {
      messages.push_back("RFID 标签 '" + tag.name + "' 接收器侧只能是 left 或 right");
      continue;
    }
    if (tag.route_edge_id < 0) {
      messages.push_back("RFID 标签 '" + tag.name + "' 缺少路网边绑定");
      continue;
    }
    if (tag.route_node_id >= 0 && !layout.route_graph.findNodeById(
        static_cast<uint16_t>(tag.route_node_id)))
    {
      messages.push_back("RFID 标签 '" + tag.name + "' 绑定的路网点不存在");
    }
    if (!layout.route_graph.yawForEdge(static_cast<uint16_t>(tag.route_edge_id))) {
      messages.push_back("RFID 标签 '" + tag.name + "' 绑定的路网边不存在或端点无效");
    }
    if (!isValidRfidDirection(tag.direction)) {
      messages.push_back("RFID 标签 '" + tag.name + "' 的车头方向只能是 auto、forward 或 reverse");
    }
  }
  return messages;
}

}  // namespace picker_studio
