#include "picker_studio/ui/launch_config_editor_widget.hpp"

#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace picker_studio
{

LaunchConfigEditorWidget::LaunchConfigEditorWidget(QWidget * parent)
: QWidget(parent)
{
  buildUi();
}

void LaunchConfigEditorWidget::buildUi()
{
  auto * layout = new QVBoxLayout(this);
  auto * form = new QFormLayout();
  use_sim_time_edit_ = new QLineEdit(this);
  config_dir_edit_ = new QLineEdit(this);
  map_file_edit_ = new QLineEdit(this);
  nav2_params_file_edit_ = new QLineEdit(this);
  slam_params_file_edit_ = new QLineEdit(this);
  roadnet_file_edit_ = new QLineEdit(this);
  autostart_edit_ = new QLineEdit(this);
  use_rviz_edit_ = new QLineEdit(this);
  use_robot_model_tools_edit_ = new QLineEdit(this);
  use_joint_state_publisher_gui_edit_ = new QLineEdit(this);
  publish_static_base_tf_edit_ = new QLineEdit(this);
  use_localization_edit_ = new QLineEdit(this);
  use_ekf_edit_ = new QLineEdit(this);
  form->addRow("use_sim_time", use_sim_time_edit_);
  form->addRow("config_dir", config_dir_edit_);
  form->addRow("map_file", map_file_edit_);
  form->addRow("nav2_params_file", nav2_params_file_edit_);
  form->addRow("slam_params_file", slam_params_file_edit_);
  form->addRow("roadnet_file", roadnet_file_edit_);
  form->addRow("autostart", autostart_edit_);
  form->addRow("use_rviz", use_rviz_edit_);
  form->addRow("use_robot_model_tools", use_robot_model_tools_edit_);
  form->addRow("use_joint_state_publisher_gui", use_joint_state_publisher_gui_edit_);
  form->addRow("publish_static_base_tf", publish_static_base_tf_edit_);
  form->addRow("use_localization", use_localization_edit_);
  form->addRow("use_ekf", use_ekf_edit_);
  layout->addLayout(form);

  node_table_ = new QTableWidget(this);
  node_table_->setColumnCount(7);
  node_table_->setHorizontalHeaderLabels({"名称", "启用", "延迟(s)", "包名", "可执行文件", "参数文件", "命名空间"});
  node_table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  node_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  layout->addWidget(node_table_);

  auto * button_row = new QHBoxLayout();
  add_node_button_ = new QPushButton("新增节点", this);
  remove_node_button_ = new QPushButton("删除节点", this);
  save_node_button_ = new QPushButton("同步节点", this);
  button_row->addWidget(add_node_button_);
  button_row->addWidget(remove_node_button_);
  button_row->addWidget(save_node_button_);
  button_row->addStretch(1);
  layout->addLayout(button_row);

  connect(add_node_button_, &QPushButton::clicked, this, [this]() { addNodeRow(); });
  connect(remove_node_button_, &QPushButton::clicked, this, [this]() { removeSelectedNodeRow(); });
  connect(save_node_button_, &QPushButton::clicked, this, [this]() { syncCurrentNodeFromTable(); });
}

void LaunchConfigEditorWidget::setConfig(const PickerCarRoadnetLaunchConfig & config)
{
  config_ = config;
  use_sim_time_edit_->setText(QString::fromStdString(config.use_sim_time));
  config_dir_edit_->setText(QString::fromStdString(config.config_dir));
  map_file_edit_->setText(QString::fromStdString(config.map_file));
  nav2_params_file_edit_->setText(QString::fromStdString(config.nav2_params_file));
  slam_params_file_edit_->setText(QString::fromStdString(config.slam_params_file));
  roadnet_file_edit_->setText(QString::fromStdString(config.roadnet_file));
  autostart_edit_->setText(QString::fromStdString(config.autostart));
  use_rviz_edit_->setText(QString::fromStdString(config.use_rviz));
  use_robot_model_tools_edit_->setText(QString::fromStdString(config.use_robot_model_tools));
  use_joint_state_publisher_gui_edit_->setText(QString::fromStdString(config.use_joint_state_publisher_gui));
  publish_static_base_tf_edit_->setText(QString::fromStdString(config.publish_static_base_tf));
  use_localization_edit_->setText(QString::fromStdString(config.use_localization));
  use_ekf_edit_->setText(QString::fromStdString(config.use_ekf));
  refreshTable();
}

PickerCarRoadnetLaunchConfig LaunchConfigEditorWidget::config() const
{
  PickerCarRoadnetLaunchConfig result = config_;
  const_cast<LaunchConfigEditorWidget *>(this)->syncCurrentNodeFromTable();
  result.nodes = config_.nodes;
  result.use_sim_time = use_sim_time_edit_->text().toStdString();
  result.config_dir = config_dir_edit_->text().toStdString();
  result.map_file = map_file_edit_->text().toStdString();
  result.nav2_params_file = nav2_params_file_edit_->text().toStdString();
  result.slam_params_file = slam_params_file_edit_->text().toStdString();
  result.roadnet_file = roadnet_file_edit_->text().toStdString();
  result.autostart = autostart_edit_->text().toStdString();
  result.use_rviz = use_rviz_edit_->text().toStdString();
  result.use_robot_model_tools = use_robot_model_tools_edit_->text().toStdString();
  result.use_joint_state_publisher_gui = use_joint_state_publisher_gui_edit_->text().toStdString();
  result.publish_static_base_tf = publish_static_base_tf_edit_->text().toStdString();
  result.use_localization = use_localization_edit_->text().toStdString();
  result.use_ekf = use_ekf_edit_->text().toStdString();
  return result;
}

void LaunchConfigEditorWidget::refreshTable()
{
  node_table_->setRowCount(static_cast<int>(config_.nodes.size()));
  for (int row = 0; row < static_cast<int>(config_.nodes.size()); ++row) {
    const auto & node = config_.nodes[row];
    auto * name_item = new QTableWidgetItem(QString::fromStdString(node.name));
    auto * enabled_item = new QTableWidgetItem(node.enabled ? "true" : "false");
    auto * delay_item = new QTableWidgetItem(QString::fromStdString(node.delay_seconds));
    auto * package_item = new QTableWidgetItem(QString::fromStdString(node.package));
    auto * executable_item = new QTableWidgetItem(QString::fromStdString(node.executable));
    auto * parameters_item = new QTableWidgetItem(QString::fromStdString(node.parameters_file));
    auto * namespace_item = new QTableWidgetItem(QString::fromStdString(node.namespace_name));
    name_item->setFlags(name_item->flags() | Qt::ItemIsEditable);
    enabled_item->setFlags(enabled_item->flags() | Qt::ItemIsEditable);
    delay_item->setFlags(delay_item->flags() | Qt::ItemIsEditable);
    package_item->setFlags(package_item->flags() | Qt::ItemIsEditable);
    executable_item->setFlags(executable_item->flags() | Qt::ItemIsEditable);
    parameters_item->setFlags(parameters_item->flags() | Qt::ItemIsEditable);
    namespace_item->setFlags(namespace_item->flags() | Qt::ItemIsEditable);
    node_table_->setItem(row, 0, name_item);
    node_table_->setItem(row, 1, enabled_item);
    node_table_->setItem(row, 2, delay_item);
    node_table_->setItem(row, 3, package_item);
    node_table_->setItem(row, 4, executable_item);
    node_table_->setItem(row, 5, parameters_item);
    node_table_->setItem(row, 6, namespace_item);
  }
}

void LaunchConfigEditorWidget::syncCurrentNodeFromTable()
{
  config_.nodes.clear();
  for (int row = 0; row < node_table_->rowCount(); ++row) {
    LaunchNodeConfig node;
    node.name = node_table_->item(row, 0) ? node_table_->item(row, 0)->text().toStdString() : "";
    node.enabled = node_table_->item(row, 1) ? node_table_->item(row, 1)->text() != "false" : true;
    node.delay_seconds = node_table_->item(row, 2) ? node_table_->item(row, 2)->text().toStdString() : "0.0";
    node.package = node_table_->item(row, 3) ? node_table_->item(row, 3)->text().toStdString() : "";
    node.executable = node_table_->item(row, 4) ? node_table_->item(row, 4)->text().toStdString() : "";
    node.parameters_file = node_table_->item(row, 5) ? node_table_->item(row, 5)->text().toStdString() : "";
    node.namespace_name = node_table_->item(row, 6) ? node_table_->item(row, 6)->text().toStdString() : "";
    config_.nodes.push_back(std::move(node));
  }
}

void LaunchConfigEditorWidget::addNodeRow()
{
  syncCurrentNodeFromTable();
  config_.nodes.push_back(LaunchNodeConfig{});
  refreshTable();
}

void LaunchConfigEditorWidget::removeSelectedNodeRow()
{
  const auto row = node_table_->currentRow();
  if (row < 0 || row >= static_cast<int>(config_.nodes.size())) {
    return;
  }
  syncCurrentNodeFromTable();
  config_.nodes.erase(config_.nodes.begin() + row);
  refreshTable();
}

}  // namespace picker_studio
