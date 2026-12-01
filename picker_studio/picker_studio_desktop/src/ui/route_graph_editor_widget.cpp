#include "picker_studio/ui/route_graph_editor_widget.hpp"

#include <algorithm>

#include <QFileDialog>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace picker_studio
{

namespace
{

int itemInt(const QTableWidget * table, const int row, const int column, const int default_value = 0)
{
  const auto * item = table->item(row, column);
  return item ? item->text().toInt() : default_value;
}

double itemDouble(const QTableWidget * table, const int row, const int column, const double default_value = 0.0)
{
  const auto * item = table->item(row, column);
  return item ? item->text().toDouble() : default_value;
}

bool itemBool(const QTableWidget * table, const int row, const int column, const bool default_value = false)
{
  const auto * item = table->item(row, column);
  if (!item) {
    return default_value;
  }

  const auto text = item->text().trimmed().toLower();
  if (text == "1" || text == "true" || text == "yes") {
    return true;
  }
  if (text == "0" || text == "false" || text == "no") {
    return false;
  }
  return default_value;
}

}  // namespace

RouteGraphEditorWidget::RouteGraphEditorWidget(QWidget * parent)
: QWidget(parent)
{
  auto * layout = new QHBoxLayout(this);

  scene_ = new WarehouseScene(this);
  view_ = new WarehouseGraphicsView(this);
  view_->setScene(scene_);

  auto * view_layout = new QVBoxLayout();
  auto * display_toolbar_layout = new QHBoxLayout();
  display_toolbar_layout->addWidget(new QLabel("显示方向", this));
  display_direction_combo_ = new QComboBox(this);
  display_direction_combo_->addItem("0°", 0);
  display_direction_combo_->addItem("90°", 90);
  display_direction_combo_->addItem("180°", 180);
  display_direction_combo_->addItem("270°", 270);
  display_toolbar_layout->addWidget(display_direction_combo_);
  refresh_current_file_button_ = new QPushButton("刷新当前文件", this);
  export_button_ = new QPushButton("导出路网", this);
  auto * load_button = new QPushButton("加载路网文件", this);
  display_toolbar_layout->addWidget(refresh_current_file_button_);
  display_toolbar_layout->addWidget(load_button);
  display_toolbar_layout->addWidget(export_button_);
  display_toolbar_layout->addStretch();
  view_layout->addLayout(display_toolbar_layout);
  view_layout->addWidget(view_);
  layout->addLayout(view_layout, 2);

  auto * right_layout = new QVBoxLayout();
  right_layout->addWidget(new QLabel("路网点", this));
  node_table_ = new QTableWidget(this);
  node_table_->setColumnCount(6);
  node_table_->setHorizontalHeaderLabels(
    {"ID", "X", "Y", "通道", "借道目标通道", "公共点"});
  node_table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  right_layout->addWidget(node_table_);

  auto * node_button_layout = new QHBoxLayout();
  add_node_button_ = new QPushButton("新增点", this);
  remove_node_button_ = new QPushButton("删除选中点", this);
  node_button_layout->addWidget(add_node_button_);
  node_button_layout->addWidget(remove_node_button_);
  right_layout->addLayout(node_button_layout);

  right_layout->addWidget(new QLabel("路网边", this));
  edge_table_ = new QTableWidget(this);
  edge_table_->setColumnCount(4);
  edge_table_->setHorizontalHeaderLabels({"ID", "起点", "终点", "正向进入"});
  edge_table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  right_layout->addWidget(edge_table_);

  auto * edge_button_layout = new QHBoxLayout();
  add_edge_button_ = new QPushButton("连接选中节点", this);
  remove_edge_button_ = new QPushButton("删除选中边", this);
  edge_button_layout->addWidget(add_edge_button_);
  edge_button_layout->addWidget(remove_edge_button_);
  right_layout->addLayout(edge_button_layout);

  auto * batch_edge_layout = new QHBoxLayout();
  batch_edge_layout->addWidget(new QLabel("批量连接", this));
  batch_edge_start_spin_ = new QSpinBox(this);
  batch_edge_start_spin_->setRange(0, 65535);
  batch_edge_end_spin_ = new QSpinBox(this);
  batch_edge_end_spin_->setRange(0, 65535);
  batch_add_edge_button_ = new QPushButton("生成连续边", this);
  batch_edge_layout->addWidget(new QLabel("起点", this));
  batch_edge_layout->addWidget(batch_edge_start_spin_);
  batch_edge_layout->addWidget(new QLabel("终点", this));
  batch_edge_layout->addWidget(batch_edge_end_spin_);
  batch_edge_layout->addWidget(batch_add_edge_button_);
  right_layout->addLayout(batch_edge_layout);

  layout->addLayout(right_layout, 3);

  connect(add_node_button_, &QPushButton::clicked, this, [this]() { addNode(); });
  connect(remove_node_button_, &QPushButton::clicked, this, [this]() { removeSelectedNodes(); });
  connect(add_edge_button_, &QPushButton::clicked, this, [this]() { addEdgeFromSelection(); });
  connect(batch_add_edge_button_, &QPushButton::clicked, this, [this]() { addSequentialEdges(); });
  connect(remove_edge_button_, &QPushButton::clicked, this, [this]() { removeSelectedEdges(); });
  connect(export_button_, &QPushButton::clicked, this, [this]() { emit exportRequested(); });
  connect(load_button, &QPushButton::clicked, this, [this]() { chooseFile(); });
  connect(refresh_current_file_button_, &QPushButton::clicked, this, [this]() {
    emit refreshCurrentFileRequested();
  });
  connect(scene_, &WarehouseScene::routeNodeMoved, this, [this](uint16_t id, double x, double y) {
    updateNodePosition(id, x, y);
  });
  connect(node_table_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *) {
    refreshScene();
  });
  connect(
    display_direction_combo_,
    qOverload<int>(&QComboBox::currentIndexChanged),
    this,
    [this](int index) {
      view_->setDisplayRotation(display_direction_combo_->itemData(index).toInt());
    });
}

void RouteGraphEditorWidget::chooseFile()
{
  const auto filepath = QFileDialog::getOpenFileName(
    this, "加载 roadnet.geojson", QString(), "GeoJSON (*.geojson)");
  if (!filepath.isEmpty()) {
    emit loadRequested(filepath);
  }
}

void RouteGraphEditorWidget::setRouteData(
  const RouteGraphModel & route_graph,
  const std::vector<RfidTagModel> & rfid_tags)
{
  current_route_graph_ = route_graph;
  rfid_tags_ = rfid_tags;

  node_table_->blockSignals(true);
  edge_table_->blockSignals(true);

  node_table_->setRowCount(static_cast<int>(route_graph.nodes.size()));
  for (int row = 0; row < static_cast<int>(route_graph.nodes.size()); ++row) {
    const auto & node = route_graph.nodes[static_cast<std::size_t>(row)];
    node_table_->setItem(row, 0, new QTableWidgetItem(QString::number(node.id)));
    node_table_->setItem(row, 1, new QTableWidgetItem(QString::number(node.x, 'f', 3)));
    node_table_->setItem(row, 2, new QTableWidgetItem(QString::number(node.y, 'f', 3)));
    node_table_->setItem(row, 3, new QTableWidgetItem(QString::number(node.passageway_index)));
    node_table_->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(node.borrow_stage_targets)));
    node_table_->setItem(row, 5, new QTableWidgetItem(node.is_public_point ? "1" : "0"));
  }

  edge_table_->setRowCount(static_cast<int>(route_graph.edges.size()));
  for (int row = 0; row < static_cast<int>(route_graph.edges.size()); ++row) {
    const auto & edge = route_graph.edges[static_cast<std::size_t>(row)];
    edge_table_->setItem(row, 0, new QTableWidgetItem(QString::number(edge.id)));
    edge_table_->setItem(row, 1, new QTableWidgetItem(QString::number(edge.start_node_id)));
    edge_table_->setItem(row, 2, new QTableWidgetItem(QString::number(edge.end_node_id)));
    edge_table_->setItem(row, 3, new QTableWidgetItem(edge.forward_entry_only ? "1" : "0"));
  }

  node_table_->blockSignals(false);
  edge_table_->blockSignals(false);
  refreshScene();
}

RouteGraphModel RouteGraphEditorWidget::routeGraph() const
{
  return currentGraphFromTables();
}

void RouteGraphEditorWidget::setRfidTags(const std::vector<RfidTagModel> & rfid_tags)
{
  rfid_tags_ = rfid_tags;
  refreshScene();
}

RouteGraphModel RouteGraphEditorWidget::currentGraphFromTables() const
{
  RouteGraphModel graph = current_route_graph_;
  graph.nodes.clear();
  graph.edges.clear();

  for (int row = 0; row < node_table_->rowCount(); ++row) {
    const auto node_id = static_cast<uint16_t>(itemInt(node_table_, row, 0, 0));
    RouteNodeModel node;
    if (const auto * existing_node = current_route_graph_.findNodeById(node_id)) {
      node = *existing_node;
    }
    node.id = node_id;
    node.x = itemDouble(node_table_, row, 1, 0.0);
    node.y = itemDouble(node_table_, row, 2, 0.0);
    node.passageway_index = itemInt(node_table_, row, 3, 0);
    node.borrow_stage_targets =
      node_table_->item(row, 4) ? node_table_->item(row, 4)->text().toStdString() : "";
    node.is_public_point = itemBool(node_table_, row, 5, false);
    graph.nodes.push_back(node);
  }

  for (int row = 0; row < edge_table_->rowCount(); ++row) {
    const auto edge_id = static_cast<uint16_t>(itemInt(edge_table_, row, 0, 0));
    RouteEdgeModel edge;
    if (const auto * existing_edge = current_route_graph_.findEdgeById(edge_id)) {
      edge = *existing_edge;
    }
    edge.id = edge_id;
    edge.start_node_id = static_cast<uint16_t>(itemInt(edge_table_, row, 1, 0));
    edge.end_node_id = static_cast<uint16_t>(itemInt(edge_table_, row, 2, 0));
    edge.forward_entry_only = itemBool(edge_table_, row, 3, false);
    graph.edges.push_back(edge);
  }

  return graph;
}

void RouteGraphEditorWidget::refreshScene()
{
  scene_->setSceneData(currentGraphFromTables(), rfid_tags_);
}

void RouteGraphEditorWidget::addNode()
{
  const auto graph = currentGraphFromTables();
  const int row = node_table_->rowCount();
  node_table_->insertRow(row);
  node_table_->setItem(row, 0, new QTableWidgetItem(QString::number(graph.nextNodeId())));
  node_table_->setItem(row, 1, new QTableWidgetItem("0.000"));
  node_table_->setItem(row, 2, new QTableWidgetItem("0.000"));
  node_table_->setItem(row, 3, new QTableWidgetItem("0"));
  node_table_->setItem(row, 4, new QTableWidgetItem(""));
  node_table_->setItem(row, 5, new QTableWidgetItem("0"));
  refreshScene();
}

void RouteGraphEditorWidget::removeSelectedNodes()
{
  auto graph = currentGraphFromTables();
  const auto ranges = node_table_->selectedRanges();
  for (const auto & range : ranges) {
    for (int row = range.bottomRow(); row >= range.topRow(); --row) {
      graph.removeNode(static_cast<uint16_t>(itemInt(node_table_, row, 0, 0)));
    }
  }
  setRouteData(graph, rfid_tags_);
}

void RouteGraphEditorWidget::addEdgeFromSelection()
{
  auto graph = currentGraphFromTables();
  auto selected_ids = scene_->selectedRouteNodeIds();
  if (selected_ids.size() != 2U) {
    return;
  }

  RouteEdgeModel edge;
  edge.id = graph.nextEdgeId();
  edge.start_node_id = selected_ids[0];
  edge.end_node_id = selected_ids[1];
  graph.edges.push_back(edge);
  setRouteData(graph, rfid_tags_);
}

void RouteGraphEditorWidget::addSequentialEdges()
{
  auto graph = currentGraphFromTables();
  const int start_id = batch_edge_start_spin_->value();
  const int end_id = batch_edge_end_spin_->value();
  if (start_id == end_id) {
    QMessageBox::information(this, "批量连接", "起点和终点相同，无需生成边。");
    return;
  }

  std::vector<uint16_t> node_ids;
  node_ids.reserve(graph.nodes.size());
  const int min_id = std::min(start_id, end_id);
  const int max_id = std::max(start_id, end_id);
  for (const auto & node : graph.nodes) {
    if (node.id >= min_id && node.id <= max_id) {
      node_ids.push_back(node.id);
    }
  }

  if (node_ids.size() < 2U) {
    QMessageBox::warning(this, "批量连接", "指定范围内少于 2 个已存在的路网点。");
    return;
  }

  std::sort(node_ids.begin(), node_ids.end());
  if (start_id > end_id) {
    std::reverse(node_ids.begin(), node_ids.end());
  }

  auto has_edge = [&graph](const uint16_t from, const uint16_t to) {
      return std::any_of(
        graph.edges.begin(), graph.edges.end(),
        [from, to](const RouteEdgeModel & edge) {
          return edge.start_node_id == from && edge.end_node_id == to;
        });
    };

  uint16_t next_edge_id = graph.nextEdgeId();
  int added_count = 0;
  int skipped_count = 0;
  for (std::size_t i = 1; i < node_ids.size(); ++i) {
    const auto from = node_ids[i - 1U];
    const auto to = node_ids[i];
    if (has_edge(from, to)) {
      ++skipped_count;
      continue;
    }

    while (std::any_of(
        graph.edges.begin(), graph.edges.end(),
        [next_edge_id](const RouteEdgeModel & edge) {return edge.id == next_edge_id;}))
    {
      ++next_edge_id;
    }

    RouteEdgeModel edge;
    edge.id = next_edge_id++;
    edge.start_node_id = from;
    edge.end_node_id = to;
    graph.edges.push_back(edge);
    ++added_count;
  }

  if (added_count == 0) {
    QMessageBox::information(
      this,
      "批量连接",
      QString("范围内连续边已存在，跳过 %1 条。").arg(skipped_count));
    return;
  }

  setRouteData(graph, rfid_tags_);
  QMessageBox::information(
    this,
    "批量连接",
    QString("已新增 %1 条连续边，跳过 %2 条已存在边。").arg(added_count).arg(skipped_count));
}

void RouteGraphEditorWidget::removeSelectedEdges()
{
  auto graph = currentGraphFromTables();
  const auto ranges = edge_table_->selectedRanges();
  for (const auto & range : ranges) {
    for (int row = range.bottomRow(); row >= range.topRow(); --row) {
      graph.removeEdge(static_cast<uint16_t>(itemInt(edge_table_, row, 0, 0)));
    }
  }
  setRouteData(graph, rfid_tags_);
}

void RouteGraphEditorWidget::updateNodePosition(const uint16_t id, const double x, const double y)
{
  for (int row = 0; row < node_table_->rowCount(); ++row) {
    if (itemInt(node_table_, row, 0, -1) != static_cast<int>(id)) {
      continue;
    }
    node_table_->blockSignals(true);
    node_table_->setItem(row, 1, new QTableWidgetItem(QString::number(x, 'f', 3)));
    node_table_->setItem(row, 2, new QTableWidgetItem(QString::number(y, 'f', 3)));
    node_table_->blockSignals(false);
    break;
  }
  refreshScene();
}

}  // namespace picker_studio
