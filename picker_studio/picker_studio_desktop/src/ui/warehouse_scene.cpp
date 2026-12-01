#include "picker_studio/ui/warehouse_scene.hpp"

#include <QBrush>
#include <QFont>
#include <QGraphicsRectItem>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsSimpleTextItem>
#include <QPen>

#include <limits>

namespace picker_studio
{

WarehouseScene::WarehouseScene(QObject * parent)
: QGraphicsScene(parent)
{
}

double WarehouseScene::sceneY(const double model_y)
{
  return -model_y;
}

double WarehouseScene::modelY(const double scene_y)
{
  return -scene_y;
}

void WarehouseScene::setSceneData(
  const RouteGraphModel & route_graph,
  const std::vector<RfidTagModel> & rfid_tags)
{
  route_graph_ = route_graph;
  rfid_tags_ = rfid_tags;
  rebuildScene();
}

std::vector<uint16_t> WarehouseScene::selectedRouteNodeIds() const
{
  std::vector<uint16_t> ids;
  for (auto * item : selectedItems()) {
    if (route_item_ids_.contains(item)) {
      ids.push_back(route_item_ids_.value(item));
    }
  }
  return ids;
}

void WarehouseScene::mouseReleaseEvent(QGraphicsSceneMouseEvent * event)
{
  QGraphicsScene::mouseReleaseEvent(event);

  for (auto it = route_item_ids_.begin(); it != route_item_ids_.end(); ++it) {
    auto * item = it.key();
    const auto id = it.value();
    auto * node = route_graph_.findNodeById(id);
    if (!node) {
      continue;
    }
    const auto position = item->pos();
    const double new_x = position.x();
    const double new_y = modelY(position.y());
    if (node->x != new_x || node->y != new_y) {
      node->x = new_x;
      node->y = new_y;
      emit routeNodeMoved(id, node->x, node->y);
    }
  }
}

void WarehouseScene::rebuildScene()
{
  clear();
  route_item_ids_.clear();
  rfid_item_names_.clear();

  constexpr double route_label_offset = 0.12;
  constexpr double route_label_scale = 0.045;
  constexpr double rfid_label_offset = 0.14;
  constexpr double rfid_label_scale = 0.05;

  QPen edge_pen(QColor(90, 90, 90));
  edge_pen.setWidthF(0.02);
  for (const auto & edge : route_graph_.edges) {
    const auto * start = route_graph_.findNodeById(edge.start_node_id);
    const auto * end = route_graph_.findNodeById(edge.end_node_id);
    if (!start || !end) {
      continue;
    }
    addLine(QLineF(start->x, sceneY(start->y), end->x, sceneY(end->y)), edge_pen);
  }

  constexpr double node_radius = 0.18;
  for (const auto & node : route_graph_.nodes) {
    const auto color = node.is_public_point ? QColor(40, 160, 80) : QColor(34, 120, 210);
    auto * item = addEllipse(
      -node_radius, -node_radius, node_radius * 2.0, node_radius * 2.0,
      QPen(Qt::black), QBrush(color));
    item->setFlag(QGraphicsItem::ItemIsMovable, true);
    item->setFlag(QGraphicsItem::ItemIsSelectable, true);
    item->setPos(node.x, sceneY(node.y));
    route_item_ids_.insert(item, node.id);

    auto * label = addSimpleText(QString::number(node.id));
    QFont label_font = label->font();
    label_font.setPointSize(8);
    label->setFont(label_font);
    label->setBrush(QBrush(QColor(40, 40, 40)));
    label->setScale(route_label_scale);
    label->setPos(node.x + route_label_offset, sceneY(node.y) + route_label_offset);
  }

  constexpr double tag_radius = 0.16;
  for (const auto & tag : rfid_tags_) {
    auto * item = addRect(
      -tag_radius, -tag_radius, tag_radius * 2.0, tag_radius * 2.0,
      QPen(Qt::darkRed), QBrush(QColor(190, 60, 60)));
    item->setPos(tag.x, sceneY(tag.y));
    item->setFlag(QGraphicsItem::ItemIsSelectable, true);
    rfid_item_names_.insert(item, QString::fromStdString(tag.name));

    auto * label = addSimpleText(QString::fromStdString(tag.name));
    label->setBrush(QBrush(Qt::darkRed));
    QFont label_font = label->font();
    label_font.setPointSize(8);
    label->setFont(label_font);
    label->setScale(rfid_label_scale);
    label->setPos(tag.x + rfid_label_offset, sceneY(tag.y) + rfid_label_offset);
  }

  QRectF bounds = itemsBoundingRect();
  if (bounds.isNull()) {
    bounds = QRectF(-5.0, -5.0, 10.0, 10.0);
  } else {
    bounds.adjust(-1.0, -1.0, 1.0, 1.0);
  }
  setSceneRect(bounds);
}

}  // namespace picker_studio
