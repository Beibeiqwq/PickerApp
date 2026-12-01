#include "picker_studio/ui/rfid_binding_editor_widget.hpp"

#include <QComboBox>
#include <QLabel>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include "picker_studio/service/rfid_topic_listener.hpp"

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

void setSideCombo(QTableWidget * table, const int row, const std::string & side)
{
  auto * combo = new QComboBox(table);
  combo->addItem("left");
  combo->addItem("right");
  combo->setCurrentText(QString::fromStdString(normalizeRfidSide(side)));
  table->setCellWidget(row, 2, combo);
}

std::string sideFromRow(const QTableWidget * table, const int row)
{
  const auto * combo = qobject_cast<QComboBox *>(table->cellWidget(row, 2));
  if (combo == nullptr) {
    return "left";
  }
  return normalizeRfidSide(combo->currentText().toStdString());
}

void setDirectionCombo(QTableWidget * table, const int row, const std::string & direction)
{
  auto * combo = new QComboBox(table);
  combo->addItem("auto");
  combo->addItem("forward");
  combo->addItem("reverse");
  combo->setCurrentText(QString::fromStdString(normalizeRfidDirection(direction)));
  table->setCellWidget(row, 7, combo);
}

std::string directionFromRow(const QTableWidget * table, const int row)
{
  const auto * combo = qobject_cast<QComboBox *>(table->cellWidget(row, 7));
  return combo == nullptr ? "auto" : normalizeRfidDirection(combo->currentText().toStdString());
}

}  // namespace

RfidBindingEditorWidget::RfidBindingEditorWidget(QWidget * parent)
: QWidget(parent)
{
  auto * layout = new QVBoxLayout(this);
  table_ = new QTableWidget(this);
  table_->setColumnCount(9);
  table_->setHorizontalHeaderLabels(
    {"名称", "RFID ID", "接收器侧", "路网点ID", "X", "Y", "路网边ID", "车头方向",
      "边正向(rad)"});
  table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
  table_->horizontalHeader()->setStretchLastSection(true);
  table_->setColumnWidth(0, 100);
  table_->setColumnWidth(1, 280);
  table_->setColumnWidth(2, 100);
  table_->setColumnWidth(3, 100);
  table_->setColumnWidth(4, 90);
  table_->setColumnWidth(5, 90);
  table_->setColumnWidth(6, 100);
  table_->setColumnWidth(7, 110);
  table_->setTextElideMode(Qt::ElideNone);
  layout->addWidget(table_);

  auto * button_layout = new QHBoxLayout();
  add_tag_button_ = new QPushButton("新增 RFID", this);
  remove_tag_button_ = new QPushButton("删除选中 RFID", this);
  import_button_ = new QPushButton("导入RFID恢复点", this);
  refresh_current_file_button_ = new QPushButton("刷新当前文件", this);
  export_button_ = new QPushButton("导出RFID恢复点", this);
  button_layout->addWidget(add_tag_button_);
  button_layout->addWidget(remove_tag_button_);
  button_layout->addWidget(import_button_);
  button_layout->addWidget(refresh_current_file_button_);
  button_layout->addWidget(export_button_);
  layout->addLayout(button_layout);

  auto * rfid_1_layout = new QHBoxLayout();
  current_rfid_1_label_ = new QLabel("当前 /picker_car/rfid_1: ", this);
  current_rfid_1_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  use_rfid_1_button_ = new QPushButton("写入选中行为 rfid_1", this);
  rfid_1_layout->addWidget(current_rfid_1_label_, 1);
  rfid_1_layout->addWidget(use_rfid_1_button_);
  layout->addLayout(rfid_1_layout);

  auto * rfid_2_layout = new QHBoxLayout();
  current_rfid_2_label_ = new QLabel("当前 /picker_car/rfid_2: ", this);
  current_rfid_2_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  use_rfid_2_button_ = new QPushButton("写入选中行为 rfid_2", this);
  rfid_2_layout->addWidget(current_rfid_2_label_, 1);
  rfid_2_layout->addWidget(use_rfid_2_button_);
  layout->addLayout(rfid_2_layout);

  connect(add_tag_button_, &QPushButton::clicked, this, [this]() { addTag(); });
  connect(remove_tag_button_, &QPushButton::clicked, this, [this]() { removeSelectedTags(); });
  connect(import_button_, &QPushButton::clicked, this, [this]() { emit importRequested(); });
  connect(refresh_current_file_button_, &QPushButton::clicked, this, [this]() {
    emit refreshCurrentFileRequested();
  });
  connect(export_button_, &QPushButton::clicked, this, [this]() { emit exportRequested(); });
  connect(table_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem * item) {
    if (item == nullptr || (item->column() != 3 && item->column() != 6)) {
      return;
    }
    refreshDerivedColumnsForRow(item->row());
  });

  connect(use_rfid_1_button_, &QPushButton::clicked, this, [this]() {
    applyCurrentRfidToSelectedRow(current_rfid_1_, "/picker_car/rfid_1");
  });
  connect(use_rfid_2_button_, &QPushButton::clicked, this, [this]() {
    applyCurrentRfidToSelectedRow(current_rfid_2_, "/picker_car/rfid_2");
  });

  rfid_topic_listener_ = std::make_unique<RfidTopicListener>(this);
  connect(rfid_topic_listener_.get(), &RfidTopicListener::rfid1Updated, this, [this](const QString & value) {
    current_rfid_1_ = value;
    current_rfid_1_label_->setText(QString("当前 /picker_car/rfid_1: %1").arg(value));
  });
  connect(rfid_topic_listener_.get(), &RfidTopicListener::rfid2Updated, this, [this](const QString & value) {
    current_rfid_2_ = value;
    current_rfid_2_label_->setText(QString("当前 /picker_car/rfid_2: %1").arg(value));
  });
}

RfidBindingEditorWidget::~RfidBindingEditorWidget() = default;

void RfidBindingEditorWidget::setRouteGraph(const RouteGraphModel & route_graph)
{
  route_graph_ = route_graph;
  refreshDerivedColumns();
}

void RfidBindingEditorWidget::setRfidTags(const std::vector<RfidTagModel> & tags)
{
  deleted_rfid_bindings_.clear();
  table_->blockSignals(true);
  table_->setRowCount(static_cast<int>(tags.size()));
  for (int row = 0; row < static_cast<int>(tags.size()); ++row) {
    const auto & tag = tags[static_cast<std::size_t>(row)];
    table_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(tag.name)));
    auto * rfid_item = new QTableWidgetItem(QString::fromStdString(tag.rfid_id));
    rfid_item->setToolTip(rfid_item->text());
    table_->setItem(row, 1, rfid_item);
    setSideCombo(table_, row, tag.side);
    table_->setItem(row, 3, new QTableWidgetItem(QString::number(tag.route_node_id)));
    table_->setItem(row, 4, new QTableWidgetItem(QString::number(tag.x, 'f', 3)));
    table_->setItem(row, 5, new QTableWidgetItem(QString::number(tag.y, 'f', 3)));
    table_->setItem(row, 6, new QTableWidgetItem(QString::number(tag.route_edge_id)));
    setDirectionCombo(table_, row, tag.direction);
    setReadOnlyItem(row, 8, "-");
  }
  table_->blockSignals(false);
  refreshDerivedColumns();
}

std::vector<std::pair<std::string, std::string>> RfidBindingEditorWidget::deletedRfidBindings() const
{
  return {deleted_rfid_bindings_.begin(), deleted_rfid_bindings_.end()};
}

void RfidBindingEditorWidget::clearDeletedRfidBindings()
{
  deleted_rfid_bindings_.clear();
}

std::vector<RfidTagModel> RfidBindingEditorWidget::rfidTags() const
{
  std::vector<RfidTagModel> tags;
  tags.reserve(static_cast<std::size_t>(table_->rowCount()));
  for (int row = 0; row < table_->rowCount(); ++row) {
    RfidTagModel tag;
    tag.name = table_->item(row, 0) ? table_->item(row, 0)->text().toStdString() : "";
    tag.rfid_id = table_->item(row, 1) ? table_->item(row, 1)->text().toStdString() : "";
    tag.side = sideFromRow(table_, row);
    tag.route_node_id = itemInt(table_, row, 3, -1);
    tag.x = itemDouble(table_, row, 4, 0.0);
    tag.y = itemDouble(table_, row, 5, 0.0);
    if (tag.route_node_id >= 0) {
      if (const auto * node = route_graph_.findNodeById(
          static_cast<uint16_t>(tag.route_node_id)))
      {
        tag.x = node->x;
        tag.y = node->y;
        tag.passageway_index = node->passageway_index;
      }
    }
    tag.route_edge_id = itemInt(table_, row, 6, -1);
    tag.direction = directionFromRow(table_, row);
    if (tag.route_edge_id >= 0) {
      if (const auto * edge = route_graph_.findEdgeById(
          static_cast<uint16_t>(tag.route_edge_id)))
      {
        if (const auto * start = route_graph_.findNodeById(edge->start_node_id)) {
          tag.passageway_index = start->passageway_index;
        }
      }
    }
    tags.push_back(tag);
  }
  return tags;
}

void RfidBindingEditorWidget::addTag()
{
  const auto name = nextRfidName(rfidTags());
  const int row = table_->rowCount();
  table_->insertRow(row);
  table_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(name)));
  table_->setItem(row, 1, new QTableWidgetItem(""));
  setSideCombo(table_, row, "left");
  table_->setItem(row, 3, new QTableWidgetItem("-1"));
  table_->setItem(row, 4, new QTableWidgetItem("0.000"));
  table_->setItem(row, 5, new QTableWidgetItem("0.000"));
  table_->setItem(row, 6, new QTableWidgetItem("-1"));
  setDirectionCombo(table_, row, "auto");
  setReadOnlyItem(row, 8, "-");
}

void RfidBindingEditorWidget::removeSelectedTags()
{
  const auto ranges = table_->selectedRanges();
  for (const auto & range : ranges) {
    for (int row = range.bottomRow(); row >= range.topRow(); --row) {
      const auto * rfid_item = table_->item(row, 1);
      const auto rfid_id = rfid_item ? rfid_item->text().trimmed().toStdString() : "";
      if (!rfid_id.empty()) {
        deleted_rfid_bindings_.emplace(rfid_id, sideFromRow(table_, row));
      }
      table_->removeRow(row);
    }
  }
}

void RfidBindingEditorWidget::refreshDerivedColumns()
{
  table_->blockSignals(true);
  for (int row = 0; row < table_->rowCount(); ++row) {
    refreshDerivedColumnsForRow(row);
  }
  table_->blockSignals(false);
}

void RfidBindingEditorWidget::refreshDerivedColumnsForRow(const int row)
{
  const auto route_node_id = itemInt(table_, row, 3, -1);
  if (route_node_id >= 0) {
    if (const auto * node = route_graph_.findNodeById(static_cast<uint16_t>(route_node_id))) {
      table_->item(row, 4)->setText(QString::number(node->x, 'f', 3));
      table_->item(row, 5)->setText(QString::number(node->y, 'f', 3));
    }
  }

  const auto route_edge_id = itemInt(table_, row, 6, -1);
  if (route_edge_id >= 0) {
    if (const auto yaw = route_graph_.yawForEdge(static_cast<uint16_t>(route_edge_id))) {
      setReadOnlyItem(row, 8, QString::number(*yaw, 'f', 6));
      return;
    }
  }

  setReadOnlyItem(row, 8, "-");
}

void RfidBindingEditorWidget::setReadOnlyItem(const int row, const int column, const QString & text)
{
  auto * item = table_->item(row, column);
  if (item == nullptr) {
    item = new QTableWidgetItem();
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    table_->setItem(row, column, item);
  }
  item->setText(text);
}

void RfidBindingEditorWidget::applyCurrentRfidToSelectedRow(
  const QString & value,
  const QString & topic_name)
{
  if (value.trimmed().isEmpty()) {
    QMessageBox::warning(this, "写入失败", QString("%1 当前没有识别到 RFID").arg(topic_name));
    return;
  }

  const auto ranges = table_->selectedRanges();
  if (ranges.empty()) {
    QMessageBox::warning(this, "写入失败", "请先选中一行 RFID 绑定记录");
    return;
  }

  const int row = ranges.front().topRow();
  auto * item = new QTableWidgetItem(QString::fromStdString(
      normalizeRfidPayload(value.toStdString())));
  item->setToolTip(item->text());
  table_->setItem(row, 1, item);
}

}  // namespace picker_studio
