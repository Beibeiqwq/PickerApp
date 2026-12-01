#include "picker_studio/ui/main_window.hpp"
#include "picker_studio/service/project_paths.hpp"

#include <filesystem>
#include <chrono>
#include <system_error>
#include <vector>

#include <QAction>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QMetaObject>
#include <QMenuBar>
#include <QMessageBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include "main_window_internal.hpp"

namespace picker_studio
{
using namespace ui_detail;

void MainWindow::openLayoutFile()
{
  const auto filepath = QFileDialog::getOpenFileName(
    this, "打开 warehouse_layout.yaml", current_layout_file_, "YAML (*.yaml *.yml)");
  if (filepath.isEmpty()) {
    return;
  }

  WarehouseLayout layout;
  std::string error;
  if (!import_service_.loadLayoutFile(filepath.toStdString(), layout, error)) {
    QMessageBox::critical(this, "打开失败", QString::fromStdString(error));
    return;
  }

  layout_ = layout;
  current_layout_file_ = filepath;
  applyLayoutToWidgets(layout_);
}

void MainWindow::saveLayoutFile()
{
  layout_ = gatherLayoutFromWidgets();
  if (!validateLayoutOrNotify(layout_)) {
    return;
  }

  const auto filepath = QFileDialog::getSaveFileName(
    this, "保存 warehouse_layout.yaml", current_layout_file_, "YAML (*.yaml *.yml)");
  if (filepath.isEmpty()) {
    return;
  }

  std::string error;
  const auto deleted_bindings = rfid_binding_editor_widget_->deletedRfidBindings();
  if (!export_service_.saveLayoutFile(
      layout_, filepath.toStdString(), error, deleted_bindings)) {
    QMessageBox::critical(this, "保存失败", QString::fromStdString(error));
    return;
  }

  current_layout_file_ = filepath;
  rfid_binding_editor_widget_->clearDeletedRfidBindings();
  reloadRfidRecoveryMap();
  QMessageBox::information(this, "保存完成", "warehouse_layout.yaml 已保存");
}

void MainWindow::importLegacyFiles()
{
  ImportPaths paths = last_import_paths_;
  const auto roadnet = QFileDialog::getOpenFileName(
    this, "选择 roadnet.geojson", QString::fromStdString(paths.roadnet_file), "GeoJSON (*.geojson)");
  if (roadnet.isEmpty()) {
    return;
  }
  const auto bt_yaml = QFileDialog::getOpenFileName(
    this, "选择 task_waypoints.yaml", QString::fromStdString(paths.bt_task_yaml_file), "YAML (*.yaml *.yml)");
  if (bt_yaml.isEmpty()) {
    return;
  }
  const auto cfg = QFileDialog::getOpenFileName(
    this, "选择 pconfig_private.cfg", QString::fromStdString(paths.pconfig_private_file), "CFG (*.cfg)");
  if (cfg.isEmpty()) {
    return;
  }

  paths.roadnet_file = roadnet.toStdString();
  paths.bt_task_yaml_file = bt_yaml.toStdString();
  paths.pconfig_private_file = cfg.toStdString();

  WarehouseLayout layout;
  std::string error;
  if (!import_service_.importLegacy(paths, layout, error)) {
    QMessageBox::critical(this, "导入失败", QString::fromStdString(error));
    return;
  }

  last_import_paths_ = paths;
  layout_ = layout;
  applyLayoutToWidgets(layout_);
}

void MainWindow::exportLegacyFiles()
{
  layout_ = gatherLayoutFromWidgets();
  if (!validateLayoutOrNotify(layout_)) {
    return;
  }

  ImportPaths paths = last_import_paths_;
  const auto roadnet = QFileDialog::getSaveFileName(
    this, "导出 roadnet.geojson", QString::fromStdString(paths.roadnet_file), "GeoJSON (*.geojson)");
  if (roadnet.isEmpty()) {
    return;
  }
  const auto bt_yaml = QFileDialog::getSaveFileName(
    this, "导出 task_waypoints.yaml", QString::fromStdString(paths.bt_task_yaml_file), "YAML (*.yaml *.yml)");
  if (bt_yaml.isEmpty()) {
    return;
  }
  const auto cfg = QFileDialog::getSaveFileName(
    this, "导出 pconfig_private.cfg", QString::fromStdString(paths.pconfig_private_file), "CFG (*.cfg)");
  if (cfg.isEmpty()) {
    return;
  }

  paths.roadnet_file = roadnet.toStdString();
  paths.bt_task_yaml_file = bt_yaml.toStdString();
  paths.pconfig_private_file = cfg.toStdString();

  std::string error;
  const auto deleted_bindings = rfid_binding_editor_widget_->deletedRfidBindings();
  if (!export_service_.exportLegacy(layout_, paths, error, deleted_bindings)) {
    QMessageBox::critical(this, "导出失败", QString::fromStdString(error));
    return;
  }

  last_import_paths_ = paths;
  rfid_binding_editor_widget_->clearDeletedRfidBindings();
  reloadRfidRecoveryMap();
  QMessageBox::information(this, "导出完成", "旧链路配置已导出");
}

void MainWindow::exportPassagewayConfig()
{
  layout_ = gatherLayoutFromWidgets();
  const auto filepath = QFileDialog::getSaveFileName(
    this,
    "导出 pconfig_private.cfg",
    QString::fromStdString(last_import_paths_.pconfig_private_file),
    "CFG (*.cfg)");
  if (filepath.isEmpty()) {
    return;
  }

  std::string error;
  if (!pconfig_private_codec_.saveToFile(layout_, filepath.toStdString(), error)) {
    QMessageBox::critical(this, "导出失败", QString::fromStdString(error));
    return;
  }

  last_import_paths_.pconfig_private_file = filepath.toStdString();
  parameter_manager_widget_->refreshCatalog();
  QMessageBox::information(this, "导出完成", "通道配置已导出");
}

void MainWindow::exportRouteGraphFile()
{
  layout_ = gatherLayoutFromWidgets();
  const auto filepath = QFileDialog::getSaveFileName(
    this,
    "导出 roadnet.geojson",
    QString::fromStdString(last_import_paths_.roadnet_file),
    "GeoJSON (*.geojson)");
  if (filepath.isEmpty()) {
    return;
  }

  std::string error;
  if (!route_graph_codec_.saveToFile(layout_.route_graph, filepath.toStdString(), error)) {
    QMessageBox::critical(this, "导出失败", QString::fromStdString(error));
    return;
  }

  last_import_paths_.roadnet_file = filepath.toStdString();
  parameter_manager_widget_->refreshCatalog();
  QMessageBox::information(this, "导出完成", "路网文件已导出");
}

void MainWindow::exportBtTaskFile()
{
  layout_ = gatherLayoutFromWidgets();
  const auto filepath = QFileDialog::getSaveFileName(
    this,
    "导出 task_waypoints.yaml",
    QString::fromStdString(last_import_paths_.bt_task_yaml_file),
    "YAML (*.yaml *.yml)");
  if (filepath.isEmpty()) {
    return;
  }

  std::string error;
  if (!bt_task_codec_.saveToYaml(layout_.bt_task_table, filepath.toStdString(), error)) {
    QMessageBox::critical(this, "导出失败", QString::fromStdString(error));
    return;
  }

  last_import_paths_.bt_task_yaml_file = filepath.toStdString();
  bt_task_editor_widget_->setCurrentFile(filepath);
  parameter_manager_widget_->refreshCatalog();
  QMessageBox::information(this, "导出完成", "BT任务已导出");
}

void MainWindow::saveBtTaskCurrentFile()
{
  layout_ = gatherLayoutFromWidgets();
  std::string error;
  if (!bt_task_codec_.saveToYaml(
      layout_.bt_task_table, last_import_paths_.bt_task_yaml_file, error))
  {
    QMessageBox::critical(this, "保存失败", QString::fromStdString(error));
    return;
  }
  bt_task_editor_widget_->setCurrentFile(
    QString::fromStdString(last_import_paths_.bt_task_yaml_file));
  parameter_manager_widget_->refreshCatalog();
  QMessageBox::information(this, "保存完成", "BT任务已保存到当前文件");
}

void MainWindow::exportRfidRecoveryFile()
{
  layout_ = gatherLayoutFromWidgets();
  const auto filepath = QFileDialog::getSaveFileName(
    this,
    "导出 rfid_recovery_poses.yaml",
    current_rfid_recovery_file_,
    "YAML (*.yaml *.yml)");
  if (filepath.isEmpty()) {
    return;
  }

  std::string error;
  const auto deleted_bindings = rfid_binding_editor_widget_->deletedRfidBindings();
  if (!export_service_.exportRfidRecoveryMap(
      layout_, filepath.toStdString(), error, deleted_bindings)) {
    QMessageBox::critical(this, "导出失败", QString::fromStdString(error));
    return;
  }

  current_rfid_recovery_file_ = filepath;
  last_import_paths_.rfid_recovery_file = filepath.toStdString();
  rfid_binding_editor_widget_->clearDeletedRfidBindings();
  reloadRfidRecoveryMap();
  parameter_manager_widget_->refreshCatalog();
  QMessageBox::information(this, "导出完成", "RFID恢复点已导出");
}

void MainWindow::exportLaunchConfigFile()
{
  const auto config = launch_config_editor_widget_->config();
  std::string error;
  if (!launch_config_codec_.saveToFile(kDefaultLaunchConfigPath, config, error)) {
    QMessageBox::warning(this, "导出失败", QString::fromStdString(error));
    return;
  }
  QMessageBox::information(this, "导出完成", "启动配置已导出");
}

void MainWindow::refreshLaunchConfigCurrentFile()
{
  auto config = defaultLaunchConfig();
  std::string error;
  if (!launch_config_codec_.loadFromFile(kDefaultLaunchConfigPath, config, error)) {
    QMessageBox::warning(this, "刷新失败", QString::fromStdString(error));
    return;
  }
  launch_config_editor_widget_->setConfig(config);
  QMessageBox::information(this, "刷新完成", "已从当前启动配置文件重新加载");
}

void MainWindow::importRfidRecoveryFile()
{
  const auto filepath = QFileDialog::getOpenFileName(
    this,
    "导入 rfid_recovery_poses.yaml",
    current_rfid_recovery_file_,
    "YAML (*.yaml *.yml)");
  if (filepath.isEmpty()) {
    return;
  }

  layout_ = gatherLayoutFromWidgets();
  std::vector<RfidTagModel> tags;
  std::string error;
  if (!import_service_.loadRfidRecoveryFile(filepath.toStdString(), layout_.route_graph, tags, error)) {
    QMessageBox::warning(this, "导入失败", QString::fromStdString(error));
    return;
  }

  layout_.rfid_tags = tags;
  rfid_binding_editor_widget_->setRouteGraph(layout_.route_graph);
  rfid_binding_editor_widget_->setRfidTags(layout_.rfid_tags);
  route_graph_editor_widget_->setRfidTags(layout_.rfid_tags);
  current_rfid_recovery_file_ = filepath;
  last_import_paths_.rfid_recovery_file = filepath.toStdString();
  QMessageBox::information(this, "导入完成", "RFID恢复点已导入");
}

void MainWindow::refreshRfidRecoveryCurrentFile()
{
  layout_ = gatherLayoutFromWidgets();
  std::vector<RfidTagModel> tags;
  std::string error;
  if (!import_service_.loadRfidRecoveryFile(
      current_rfid_recovery_file_.toStdString(), layout_.route_graph, tags, error))
  {
    QMessageBox::warning(this, "刷新失败", QString::fromStdString(error));
    return;
  }

  layout_.rfid_tags = tags;
  rfid_binding_editor_widget_->setRouteGraph(layout_.route_graph);
  rfid_binding_editor_widget_->setRfidTags(layout_.rfid_tags);
  route_graph_editor_widget_->setRfidTags(layout_.rfid_tags);
  QMessageBox::information(this, "刷新完成", "已从当前 rfid_recovery_poses.yaml 重新加载 RFID");
}

void MainWindow::refreshRouteGraphCurrentFile()
{
  RouteGraphModel graph;
  std::string error;
  if (!route_graph_codec_.loadFromFile(last_import_paths_.roadnet_file, graph, error)) {
    QMessageBox::warning(this, "刷新失败", QString::fromStdString(error));
    return;
  }

  layout_ = gatherLayoutFromWidgets();
  layout_.route_graph = graph;
  rfid_binding_editor_widget_->setRouteGraph(layout_.route_graph);
  bt_task_editor_widget_->setRouteGraph(layout_.route_graph);
  layout_.rfid_tags = rfid_binding_editor_widget_->rfidTags();
  route_graph_editor_widget_->setRouteData(layout_.route_graph, layout_.rfid_tags);
  QMessageBox::information(this, "刷新完成", "已从当前 roadnet.geojson 重新加载路网");
}

void MainWindow::refreshBtTaskCurrentFile()
{
  BtTaskTableModel model;
  std::string error;
  if (!bt_task_codec_.loadFromYaml(last_import_paths_.bt_task_yaml_file, model, error)) {
    QMessageBox::warning(this, "刷新失败", QString::fromStdString(error));
    return;
  }

  layout_ = gatherLayoutFromWidgets();
  layout_.bt_task_table = model;
  bt_task_editor_widget_->setRouteGraph(layout_.route_graph);
  bt_task_editor_widget_->setTaskTable(layout_.bt_task_table);
  bt_task_editor_widget_->setCurrentFile(
    QString::fromStdString(last_import_paths_.bt_task_yaml_file));
  QMessageBox::information(this, "刷新完成", "已从当前 task_waypoints.yaml 重新加载BT任务");
}

void MainWindow::loadBtTaskFile(const QString & filepath)
{
  BtTaskTableModel model;
  std::string error;
  if (!bt_task_codec_.loadFromYaml(filepath.toStdString(), model, error)) {
    QMessageBox::warning(this, "加载失败", QString::fromStdString(error));
    return;
  }
  layout_ = gatherLayoutFromWidgets();
  layout_.bt_task_table = model;
  last_import_paths_.bt_task_yaml_file = filepath.toStdString();
  bt_task_editor_widget_->setRouteGraph(layout_.route_graph);
  bt_task_editor_widget_->setTaskTable(model);
  bt_task_editor_widget_->setCurrentFile(filepath);
}

void MainWindow::loadRouteGraphFile(const QString & filepath)
{
  RouteGraphModel graph;
  std::string error;
  if (!route_graph_codec_.loadFromFile(filepath.toStdString(), graph, error)) {
    QMessageBox::warning(this, "加载失败", QString::fromStdString(error));
    return;
  }
  layout_ = gatherLayoutFromWidgets();
  layout_.route_graph = graph;
  last_import_paths_.roadnet_file = filepath.toStdString();
  route_graph_editor_widget_->setRouteData(layout_.route_graph, layout_.rfid_tags);
  bt_task_editor_widget_->setRouteGraph(layout_.route_graph);
  rfid_binding_editor_widget_->setRouteGraph(layout_.route_graph);
}

void MainWindow::generateBtTasks()
{
  layout_ = gatherLayoutFromWidgets();
  layout_.bt_task_table = bt_task_generation_service_.generate(layout_);
  applyLayoutToWidgets(layout_);
}

void MainWindow::validateCurrentLayout()
{
  layout_ = gatherLayoutFromWidgets();
  const auto messages = warehouse_layout_validator_.validate(layout_);
  if (messages.empty()) {
    QMessageBox::information(this, "校验通过", "当前仓库布局没有发现明显问题");
    return;
  }

  QMessageBox::warning(this, "校验失败", joinMessages(messages));
}

bool MainWindow::validateLayoutOrNotify(const WarehouseLayout & layout) const
{
  const auto messages = warehouse_layout_validator_.validate(layout);
  if (messages.empty()) {
    return true;
  }

  QMessageBox::warning(
    const_cast<MainWindow *>(this),
    "布局校验失败",
    joinMessages(messages));
  return false;
}

bool MainWindow::openDedicatedConfig(const std::string & filepath, std::string & error)
{
  if (filenameIs(filepath, "roadnet.geojson")) {
    RouteGraphModel graph;
    if (!route_graph_codec_.loadFromFile(filepath, graph, error)) {
      return false;
    }
    layout_.route_graph = graph;
    route_graph_editor_widget_->setRouteData(layout_.route_graph, layout_.rfid_tags);
    bt_task_editor_widget_->setRouteGraph(layout_.route_graph);
    showPage(route_graph_editor_widget_);
    return true;
  }

  if (filenameIs(filepath, "task_waypoints.yaml")) {
    BtTaskTableModel model;
    if (!bt_task_codec_.loadFromYaml(filepath, model, error)) {
      return false;
    }
    layout_.bt_task_table = model;
    last_import_paths_.bt_task_yaml_file = filepath;
    bt_task_editor_widget_->setTaskTable(layout_.bt_task_table);
    bt_task_editor_widget_->setCurrentFile(QString::fromStdString(filepath));
    showPage(bt_task_editor_widget_);
    return true;
  }

  if (filenameIs(filepath, "rfid_recovery_poses.yaml")) {
    std::vector<RfidTagModel> tags;
    if (!import_service_.loadRfidRecoveryFile(filepath, layout_.route_graph, tags, error)) {
      return false;
    }
    layout_.rfid_tags = tags;
    rfid_binding_editor_widget_->setRouteGraph(layout_.route_graph);
    rfid_binding_editor_widget_->setRfidTags(layout_.rfid_tags);
    route_graph_editor_widget_->setRfidTags(layout_.rfid_tags);
    current_rfid_recovery_file_ = QString::fromStdString(filepath);
    last_import_paths_.rfid_recovery_file = filepath;
    showPage(rfid_binding_editor_widget_);
    return true;
  }

  error = "暂不支持的专用配置文件: " + filepath;
  return false;
}

bool MainWindow::saveDedicatedConfig(const std::string & filepath, std::string & error)
{
  layout_ = gatherLayoutFromWidgets();

  if (filenameIs(filepath, "roadnet.geojson")) {
    if (!route_graph_codec_.saveToFile(layout_.route_graph, filepath, error)) {
      return false;
    }
    parameter_manager_widget_->refreshCatalog();
    return true;
  }

  if (filenameIs(filepath, "task_waypoints.yaml")) {
    if (!bt_task_codec_.saveToYaml(layout_.bt_task_table, filepath, error)) {
      return false;
    }
    parameter_manager_widget_->refreshCatalog();
    return true;
  }

  if (filenameIs(filepath, "rfid_recovery_poses.yaml")) {
    const auto deleted_bindings = rfid_binding_editor_widget_->deletedRfidBindings();
    if (!export_service_.exportRfidRecoveryMap(layout_, filepath, error, deleted_bindings)) {
      return false;
    }
    current_rfid_recovery_file_ = QString::fromStdString(filepath);
    last_import_paths_.rfid_recovery_file = filepath;
    rfid_binding_editor_widget_->clearDeletedRfidBindings();
    reloadRfidRecoveryMap();
    parameter_manager_widget_->refreshCatalog();
    return true;
  }

  if (filenameIs(filepath, "picker_car_roadnet.launch.yaml")) {
    const auto config = launch_config_editor_widget_->config();
    if (!launch_config_codec_.saveToFile(filepath, config, error)) {
      return false;
    }
    parameter_manager_widget_->refreshCatalog();
    return true;
  }

  error = "暂不支持的专用配置文件: " + filepath;
  return false;
}

}  // namespace picker_studio
