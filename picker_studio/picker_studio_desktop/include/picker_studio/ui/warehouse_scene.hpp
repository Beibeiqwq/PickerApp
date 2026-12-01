#pragma once

#include <QGraphicsScene>
#include <QHash>
#include <QString>

#include <vector>

#include "picker_studio/model/rfid_binding_model.hpp"
#include "picker_studio/model/route_graph_model.hpp"

namespace picker_studio
{

class WarehouseScene : public QGraphicsScene
{
  Q_OBJECT

public:
  explicit WarehouseScene(QObject * parent = nullptr);

  void setSceneData(
    const RouteGraphModel & route_graph,
    const std::vector<RfidTagModel> & rfid_tags);

  std::vector<uint16_t> selectedRouteNodeIds() const;

signals:
  void routeNodeMoved(uint16_t id, double x, double y);
  void rfidTagMoved(const QString & name, double x, double y);

protected:
  void mouseReleaseEvent(QGraphicsSceneMouseEvent * event) override;

private:
  static double sceneY(double model_y);
  static double modelY(double scene_y);
  void rebuildScene();

  RouteGraphModel route_graph_;
  std::vector<RfidTagModel> rfid_tags_;
  QHash<QGraphicsItem *, uint16_t> route_item_ids_;
  QHash<QGraphicsItem *, QString> rfid_item_names_;
};

}  // namespace picker_studio
