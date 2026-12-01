#include "picker_studio/ui/bt_task_editor_widget.hpp"

#include <QComboBox>
#include <QColor>
#include <QBrush>
#include <QFileDialog>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <array>
#include <algorithm>
#include <limits>
#include <utility>

namespace picker_studio
{

namespace
{

QTableWidgetItem * createCheckItem(const bool checked)
{
  auto * item = new QTableWidgetItem();
  item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
  return item;
}

int itemInt(const QTableWidget * table, const int row, const int column, const int default_value = 0)
{
  const auto * item = table->item(row, column);
  return item ? item->text().toInt() : default_value;
}

bool itemChecked(const QTableWidget * table, const int row, const int column)
{
  const auto * item = table->item(row, column);
  return item && item->checkState() == Qt::Checked;
}

const std::array<std::pair<const char *, const char *>, 4> kActionOptions{{
  {"普通路网点", "TRANSIT"},
  {"抓取路网点", "PICK"},
  {"卸货路网点", "DUMP"},
  {"充电路网点", "CHARGE"},
}};

const std::array<std::pair<const char *, int>, 4> kShelfSideOptions{{
  {"无", 0},
  {"左", 1},
  {"右", 2},
  {"全部", 3},
}};

QComboBox * createActionCombo(QWidget * parent, const std::string & action)
{
  auto * combo = new QComboBox(parent);
  for (const auto & option : kActionOptions) {
    combo->addItem(QString::fromUtf8(option.first), QString::fromUtf8(option.second));
  }

  const auto action_text = QString::fromStdString(action);
  int index = combo->findData(action_text);
  if (index < 0 && !action.empty()) {
    combo->addItem(action_text, action_text);
    index = combo->count() - 1;
  }
  combo->setCurrentIndex(index >= 0 ? index : 0);
  return combo;
}

QComboBox * createShelfSideCombo(QWidget * parent, const int shelf_side)
{
  auto * combo = new QComboBox(parent);
  for (const auto & option : kShelfSideOptions) {
    combo->addItem(QString::fromUtf8(option.first), option.second);
  }

  const int index = combo->findData(shelf_side);
  combo->setCurrentIndex(index >= 0 ? index : 0);
  return combo;
}

std::string actionFromCombo(const QComboBox * combo)
{
  return combo ? combo->currentData().toString().toStdString() : "TRANSIT";
}

int shelfSideFromCombo(const QComboBox * combo)
{
  return combo ? combo->currentData().toInt() : 0;
}

BtTaskTableModel sortedTaskTable(BtTaskTableModel model)
{
  std::sort(model.tasks.begin(), model.tasks.end(), [](const BtTaskModel & lhs, const BtTaskModel & rhs) {
    if (lhs.order != rhs.order) {
      return lhs.order < rhs.order;
    }
    return lhs.waypoint < rhs.waypoint;
  });
  for (std::size_t i = 0; i < model.tasks.size(); ++i) {
    model.tasks[i].order = static_cast<int>(i + 1);
  }
  return model;
}

}  // namespace

BtTaskEditorWidget::BtTaskEditorWidget(QWidget * parent)
: QWidget(parent)
{
  auto * layout = new QVBoxLayout(this);
  current_file_label_ = new QLabel("当前文件：未加载", this);
  current_file_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(current_file_label_);
  table_ = new QTableWidget(this);
  table_->setColumnCount(10);
  table_->setHorizontalHeaderLabels(
    {"启用", "顺序", "动作", "名称", "GOAL_ID", "起点", "终点", "通道", "侧", "层"});
  table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  layout->addWidget(table_);

  auto * button_layout = new QHBoxLayout();
  add_task_button_ = new QPushButton("新增任务", this);
  remove_task_button_ = new QPushButton("删除选中任务", this);
  refresh_current_file_button_ = new QPushButton("刷新当前文件", this);
  save_current_file_button_ = new QPushButton("保存当前文件", this);
  export_button_ = new QPushButton("导出BT任务", this);
  auto * load_button = new QPushButton("加载任务文件", this);
  button_layout->addWidget(add_task_button_);
  button_layout->addWidget(remove_task_button_);
  button_layout->addWidget(refresh_current_file_button_);
  button_layout->addWidget(save_current_file_button_);
  button_layout->addWidget(load_button);
  button_layout->addWidget(export_button_);
  layout->addLayout(button_layout);

  connect(add_task_button_, &QPushButton::clicked, this, [this]() { addTask(); });
  connect(remove_task_button_, &QPushButton::clicked, this, [this]() { removeSelectedTasks(); });
  connect(refresh_current_file_button_, &QPushButton::clicked, this, [this]() {
    emit refreshCurrentFileRequested();
  });
  connect(save_current_file_button_, &QPushButton::clicked, this, [this]() {
    emit saveCurrentFileRequested();
  });
  connect(export_button_, &QPushButton::clicked, this, [this]() { emit exportRequested(); });
  connect(load_button, &QPushButton::clicked, this, [this]() { chooseFile(); });
  connect(table_, &QTableWidget::itemChanged, this, &BtTaskEditorWidget::handleItemChanged);
}

void BtTaskEditorWidget::chooseFile()
{
  const auto filepath = QFileDialog::getOpenFileName(
    this, "加载 BT 任务文件", QString(), "YAML (*.yaml *.yml)");
  if (!filepath.isEmpty()) {
    emit loadRequested(filepath);
  }
}

void BtTaskEditorWidget::setRouteGraph(const RouteGraphModel & route_graph)
{
  route_graph_ = route_graph;
}

void BtTaskEditorWidget::setCurrentFile(const QString & filepath)
{
  current_file_label_->setText("当前文件：" + filepath);
}

void BtTaskEditorWidget::setTaskTable(const BtTaskTableModel & model)
{
  const QSignalBlocker blocker(table_);
  const auto sorted_model = sortedTaskTable(model);
  table_->setRowCount(static_cast<int>(sorted_model.tasks.size()));
  for (int row = 0; row < static_cast<int>(sorted_model.tasks.size()); ++row) {
    const auto & task = sorted_model.tasks[static_cast<std::size_t>(row)];
    table_->setItem(row, 0, createCheckItem(task.enabled));
    table_->setItem(row, 1, new QTableWidgetItem(QString::number(task.order)));
    table_->setCellWidget(row, 2, createActionCombo(table_, task.action));
    table_->setItem(row, 3, new QTableWidgetItem(QString::fromStdString(task.waypoint)));
    table_->setItem(row, 4, new QTableWidgetItem(QString::number(task.goal_id)));
    table_->setItem(row, 5, new QTableWidgetItem(QString::number(task.start_node_id)));
    table_->setItem(row, 6, new QTableWidgetItem(QString::number(task.end_node_id)));
    table_->setItem(row, 7, new QTableWidgetItem(QString::number(task.passageway_index)));
    table_->setCellWidget(row, 8, createShelfSideCombo(table_, task.shelf_side));
    table_->setItem(row, 9, new QTableWidgetItem(QString::number(task.layer_index)));
    if (task.end_node_id_missing) {
      const QColor warning_color(255, 225, 225);
      for (int column = 0; column < table_->columnCount(); ++column) {
        if (auto * item = table_->item(row, column)) {
          item->setBackground(warning_color);
          item->setToolTip("缺少 END_NODE_ID，请补充终点节点");
        }
      }
      if (auto * end_item = table_->item(row, 6)) {
        end_item->setForeground(QColor(180, 0, 0));
        end_item->setToolTip("该值由旧格式推断，缺少明确 END_NODE_ID");
      }
    }
  }
}

void BtTaskEditorWidget::replaceWithGeneratedTasks(const BtTaskTableModel & model)
{
  setTaskTable(model);
}

BtTaskTableModel BtTaskEditorWidget::taskTable() const
{
  BtTaskTableModel model;
  for (int row = 0; row < table_->rowCount(); ++row) {
    BtTaskModel task;
    task.enabled = itemChecked(table_, row, 0);
    task.order = itemInt(table_, row, 1, row + 1);
    task.action = actionFromCombo(qobject_cast<QComboBox *>(table_->cellWidget(row, 2)));
    task.waypoint = table_->item(row, 3) ? table_->item(row, 3)->text().toStdString() : "";
    task.goal_id = static_cast<int16_t>(itemInt(table_, row, 4, 0));
    task.start_node_id = static_cast<int16_t>(itemInt(table_, row, 5, task.goal_id));
    task.end_node_id = static_cast<int16_t>(itemInt(table_, row, 6, task.goal_id));
    task.passageway_index = itemInt(table_, row, 7, 0);
    task.shelf_side = shelfSideFromCombo(qobject_cast<QComboBox *>(table_->cellWidget(row, 8)));
    task.layer_index = itemInt(table_, row, 9, 0);
    task.end_node_id_missing = table_->item(row, 6) &&
      table_->item(row, 6)->foreground().color() == QColor(180, 0, 0);
    model.tasks.push_back(task);
  }
  return sortedTaskTable(model);
}

void BtTaskEditorWidget::addTask()
{
  const int row = table_->rowCount();
  table_->insertRow(row);
  table_->setItem(row, 0, createCheckItem(true));
  table_->setItem(row, 1, new QTableWidgetItem(QString::number(row + 1)));
  table_->setCellWidget(row, 2, createActionCombo(table_, "TRANSIT"));
  table_->setItem(row, 3, new QTableWidgetItem(""));
  table_->setItem(row, 4, new QTableWidgetItem("0"));
  table_->setItem(row, 5, new QTableWidgetItem("0"));
  table_->setItem(row, 6, new QTableWidgetItem("0"));
  table_->setItem(row, 7, new QTableWidgetItem("0"));
  table_->setCellWidget(row, 8, createShelfSideCombo(table_, 0));
  table_->setItem(row, 9, new QTableWidgetItem("0"));
}

void BtTaskEditorWidget::removeSelectedTasks()
{
  const auto ranges = table_->selectedRanges();
  for (const auto & range : ranges) {
    for (int row = range.bottomRow(); row >= range.topRow(); --row) {
      table_->removeRow(row);
    }
  }
  setTaskTable(taskTable());
}

void BtTaskEditorWidget::handleItemChanged(QTableWidgetItem * item)
{
  if (!item) {
    return;
  }
  if (item->column() == 1) {
    setTaskTable(taskTable());
    return;
  }
  if (item->column() == 4 || item->column() == 5 || item->column() == 6) {
    syncPassagewayFromGoalId(item->row());
  }
  if (item->column() == 6 && item->text().toInt() > 0) {
    const QSignalBlocker blocker(table_);
    for (int column = 0; column < table_->columnCount(); ++column) {
      if (auto * row_item = table_->item(item->row(), column)) {
        row_item->setBackground(QBrush());
        row_item->setToolTip(QString());
      }
    }
    item->setForeground(QBrush());
  }
}

void BtTaskEditorWidget::syncPassagewayFromGoalId(const int row)
{
  const int goal_id = itemInt(table_, row, 5, itemInt(table_, row, 4, 0));
  if (goal_id <= 0) {
    return;
  }
  if (goal_id > static_cast<int>(std::numeric_limits<uint16_t>::max())) {
    return;
  }

  const auto * node = route_graph_.findNodeById(static_cast<uint16_t>(goal_id));
  if (!node) {
    return;
  }

  const QSignalBlocker blocker(table_);
  table_->setItem(row, 7, new QTableWidgetItem(QString::number(node->passageway_index)));
}

}  // namespace picker_studio
