#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace picker_studio
{

struct RouteNodeModel
{
  uint16_t id{0};
  std::string name;
  double x{0.0};
  double y{0.0};
  int passageway_index{0};
  bool is_public_point{false};
  std::string borrow_stage_targets;
  std::string task_action;
  int shelf_side{0};
  int layer_index{0};
  nlohmann::json geojson_properties{nlohmann::json::object()};
};

struct RouteEdgeModel
{
  uint16_t id{0};
  uint16_t start_node_id{0};
  uint16_t end_node_id{0};
  bool forward_entry_only{false};
  std::string geojson_geometry_type{"MultiLineString"};
  nlohmann::json geojson_properties{nlohmann::json::object()};
};

class RouteGraphModel
{
public:
  std::vector<RouteNodeModel> nodes;
  std::vector<RouteEdgeModel> edges;
  nlohmann::json geojson_root{nlohmann::json::object()};

  uint16_t nextNodeId() const;
  uint16_t nextEdgeId() const;
  RouteNodeModel * findNodeById(uint16_t id);
  const RouteNodeModel * findNodeById(uint16_t id) const;
  RouteEdgeModel * findEdgeById(uint16_t id);
  const RouteEdgeModel * findEdgeById(uint16_t id) const;
  std::optional<double> yawForEdge(uint16_t id) const;
  const RouteEdgeModel * findNearestEdge(double x, double y) const;
  bool removeNode(uint16_t id);
  bool removeEdge(uint16_t id);
};

}  // namespace picker_studio
