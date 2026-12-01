#pragma once

#include <QComboBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QWidget>

#include <vector>

#include "picker_studio/model/rfid_binding_model.hpp"
#include "picker_studio/model/route_graph_model.hpp"
#include "picker_studio/ui/warehouse_graphics_view.hpp"
#include "picker_studio/ui/warehouse_scene.hpp"

namespace picker_studio
{

class RouteGraphEditorWidget : public QWidget
{
  Q_OBJECT

public:
  explicit RouteGraphEditorWidget(QWidget * parent = nullptr);

  void setRouteData(
    const RouteGraphModel & route_graph,
    const std::vector<RfidTagModel> & rfid_tags);

  RouteGraphModel routeGraph() const;
  void setRfidTags(const std::vector<RfidTagModel> & rfid_tags);

signals:
  void loadRequested(const QString & filepath);
  void exportRequested();
  void refreshCurrentFileRequested();

private:
  void chooseFile();
  RouteGraphModel currentGraphFromTables() const;
  void refreshScene();
  void addNode();
  void removeSelectedNodes();
  void addEdgeFromSelection();
  void addSequentialEdges();
  void removeSelectedEdges();
  void updateNodePosition(uint16_t id, double x, double y);

  RouteGraphModel current_route_graph_;
  std::vector<RfidTagModel> rfid_tags_;
  WarehouseScene * scene_{nullptr};
  WarehouseGraphicsView * view_{nullptr};
  QComboBox * display_direction_combo_{nullptr};
  QTableWidget * node_table_{nullptr};
  QTableWidget * edge_table_{nullptr};
  QPushButton * add_node_button_{nullptr};
  QPushButton * remove_node_button_{nullptr};
  QPushButton * add_edge_button_{nullptr};
  QPushButton * remove_edge_button_{nullptr};
  QSpinBox * batch_edge_start_spin_{nullptr};
  QSpinBox * batch_edge_end_spin_{nullptr};
  QPushButton * batch_add_edge_button_{nullptr};
  QPushButton * export_button_{nullptr};
  QPushButton * refresh_current_file_button_{nullptr};
};

}  // namespace picker_studio
