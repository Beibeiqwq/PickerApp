#include "picker_studio/model/route_graph_model.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace picker_studio
{

uint16_t RouteGraphModel::nextNodeId() const
{
  uint16_t next_id = 1;
  for (const auto & node : nodes) {
    next_id = std::max<uint16_t>(next_id, static_cast<uint16_t>(node.id + 1U));
  }
  return next_id;
}

uint16_t RouteGraphModel::nextEdgeId() const
{
  uint16_t next_id = 1;
  for (const auto & edge : edges) {
    next_id = std::max<uint16_t>(next_id, static_cast<uint16_t>(edge.id + 1U));
  }
  return next_id;
}

RouteNodeModel * RouteGraphModel::findNodeById(const uint16_t id)
{
  auto it = std::find_if(nodes.begin(), nodes.end(), [id](const RouteNodeModel & node) {
    return node.id == id;
  });
  return it == nodes.end() ? nullptr : &(*it);
}

const RouteNodeModel * RouteGraphModel::findNodeById(const uint16_t id) const
{
  auto it = std::find_if(nodes.begin(), nodes.end(), [id](const RouteNodeModel & node) {
    return node.id == id;
  });
  return it == nodes.end() ? nullptr : &(*it);
}

RouteEdgeModel * RouteGraphModel::findEdgeById(const uint16_t id)
{
  auto it = std::find_if(edges.begin(), edges.end(), [id](const RouteEdgeModel & edge) {
    return edge.id == id;
  });
  return it == edges.end() ? nullptr : &(*it);
}

const RouteEdgeModel * RouteGraphModel::findEdgeById(const uint16_t id) const
{
  auto it = std::find_if(edges.begin(), edges.end(), [id](const RouteEdgeModel & edge) {
    return edge.id == id;
  });
  return it == edges.end() ? nullptr : &(*it);
}

std::optional<double> RouteGraphModel::yawForEdge(const uint16_t id) const
{
  const auto * edge = findEdgeById(id);
  if (edge == nullptr) {
    return std::nullopt;
  }
  const auto * start = findNodeById(edge->start_node_id);
  const auto * end = findNodeById(edge->end_node_id);
  if (start == nullptr || end == nullptr) {
    return std::nullopt;
  }
  const double dx = end->x - start->x;
  const double dy = end->y - start->y;
  if (dx * dx + dy * dy <= 1e-12) {
    return std::nullopt;
  }
  return std::atan2(dy, dx);
}

const RouteEdgeModel * RouteGraphModel::findNearestEdge(const double x, const double y) const
{
  const RouteEdgeModel * nearest = nullptr;
  double nearest_distance_sq = std::numeric_limits<double>::max();
  for (const auto & edge : edges) {
    const auto * start = findNodeById(edge.start_node_id);
    const auto * end = findNodeById(edge.end_node_id);
    if (start == nullptr || end == nullptr) {
      continue;
    }
    const double vx = end->x - start->x;
    const double vy = end->y - start->y;
    const double length_sq = vx * vx + vy * vy;
    if (length_sq <= 1e-12) {
      continue;
    }
    const double t = std::clamp(
      ((x - start->x) * vx + (y - start->y) * vy) / length_sq, 0.0, 1.0);
    const double dx = x - (start->x + t * vx);
    const double dy = y - (start->y + t * vy);
    const double distance_sq = dx * dx + dy * dy;
    if (distance_sq < nearest_distance_sq) {
      nearest_distance_sq = distance_sq;
      nearest = &edge;
    }
  }
  return nearest;
}

bool RouteGraphModel::removeNode(const uint16_t id)
{
  const auto node_it = std::remove_if(nodes.begin(), nodes.end(), [id](const RouteNodeModel & node) {
    return node.id == id;
  });
  if (node_it == nodes.end()) {
    return false;
  }
  nodes.erase(node_it, nodes.end());
  edges.erase(
    std::remove_if(edges.begin(), edges.end(), [id](const RouteEdgeModel & edge) {
      return edge.start_node_id == id || edge.end_node_id == id;
    }),
    edges.end());
  return true;
}

bool RouteGraphModel::removeEdge(const uint16_t id)
{
  const auto edge_it = std::remove_if(edges.begin(), edges.end(), [id](const RouteEdgeModel & edge) {
    return edge.id == id;
  });
  if (edge_it == edges.end()) {
    return false;
  }
  edges.erase(edge_it, edges.end());
  return true;
}

}  // namespace picker_studio
