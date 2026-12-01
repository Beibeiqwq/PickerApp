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

MainWindow::MainWindow(QWidget * parent)
: QMainWindow(parent)
{
  setWindowTitle("Picker 小车总控中心");
  resize(1440, 900);

  auto * central = new QWidget(this);
  auto * central_layout = new QHBoxLayout(central);
  central_layout->setContentsMargins(0, 0, 0, 0);
  sidebar_ = new QTreeWidget(central);
  sidebar_->setHeaderHidden(true);
  sidebar_->setObjectName("navigationTree");
  sidebar_->setMaximumWidth(230);
  sidebar_->setMinimumWidth(210);
  page_stack_ = new QStackedWidget(central);

  ros_adapter_ = std::make_shared<RosAdapter>("picker_studio");
  system_status_widget_ = new SystemStatusWidget(this, ros_adapter_);
  launch_center_widget_ = new LaunchCenterWidget(this, ros_adapter_);
  vehicle_settings_widget_ = new VehicleSettingsWidget(this, ros_adapter_);
  diagnostics_widget_ = new DiagnosticsWidget(this, DiagnosticsWidget::Page::Device, ros_adapter_);
  imu_calibration_widget_ = new DiagnosticsWidget(this, DiagnosticsWidget::Page::Imu, ros_adapter_);
  weighing_calibration_widget_ = new DiagnosticsWidget(
    this, DiagnosticsWidget::Page::Weighing, ros_adapter_);
  odom_calibration_widget_ = new OdomCalibrationWidget(this, ros_adapter_);
  safety_gateway_widget_ = new SafetyGatewayWidget(this, ros_adapter_);
  passageway_editor_widget_ = new PassagewayEditorWidget(this);
  route_graph_editor_widget_ = new RouteGraphEditorWidget(this);
  bt_task_editor_widget_ = new BtTaskEditorWidget(this);
  rfid_binding_editor_widget_ = new RfidBindingEditorWidget(this);
  rfid_route_point_debug_widget_ = new RfidRoutePointDebugWidget(this, ros_adapter_);
  nav_controller_tuner_widget_ = new NavControllerTunerWidget(this, ros_adapter_);
  parameter_manager_widget_ = new ParameterManagerWidget(this);
  launch_config_editor_widget_ = new LaunchConfigEditorWidget(this);

  auto add_group = [this](const QString & title) {
      auto * item = new QTreeWidgetItem(sidebar_);
      item->setText(0, title);
      item->setFlags(Qt::ItemIsEnabled);
      return item;
    };
  auto add_page = [this](QTreeWidgetItem * group, const QString & title, QWidget * page) {
      const int index = page_stack_->addWidget(page);
      auto * item = new QTreeWidgetItem(group);
      item->setText(0, title);
      item->setData(0, Qt::UserRole, index);
      return item;
    };

  auto * status_group = add_group("总控");
  auto * status_item = add_page(status_group, "运行总览", system_status_widget_);
  add_page(status_group, "启动中心", launch_center_widget_);

  auto * settings_group = add_group("参数调整");
  add_page(settings_group, "节点参数", vehicle_settings_widget_);
  add_page(settings_group, "整车启动编排", launch_config_editor_widget_);
  add_page(settings_group, "高级参数", parameter_manager_widget_);

  auto * warehouse_group = add_group("任务与路网");
  add_page(warehouse_group, "BT 任务", bt_task_editor_widget_);
  add_page(warehouse_group, "路网 ID", route_graph_editor_widget_);
  add_page(warehouse_group, "RFID 路网点", rfid_route_point_debug_widget_);
  add_page(warehouse_group, "RFID 绑定", rfid_binding_editor_widget_);
  add_page(warehouse_group, "通道配置", passageway_editor_widget_);

  auto * diagnostics_group = add_group("诊断调试");
  add_page(diagnostics_group, "设备诊断", diagnostics_widget_);
  add_page(diagnostics_group, "里程计校准", odom_calibration_widget_);
  add_page(diagnostics_group, "安全监控与状态上报", safety_gateway_widget_);
  add_page(diagnostics_group, "传感器 IMU 标定", imu_calibration_widget_);
  add_page(diagnostics_group, "称重对齐与校准", weighing_calibration_widget_);
  add_page(diagnostics_group, "导航控制调参", nav_controller_tuner_widget_);

  sidebar_->expandAll();
  sidebar_->setCurrentItem(status_item);
  page_stack_->setCurrentWidget(system_status_widget_);
  connect(sidebar_, &QTreeWidget::currentItemChanged, this,
    [this](QTreeWidgetItem * current, QTreeWidgetItem *) {
      if (!current) {
        return;
      }
      bool ok = false;
      const int index = current->data(0, Qt::UserRole).toInt(&ok);
      if (ok && index >= 0) {
        page_stack_->setCurrentIndex(index);
      }
    });

  central_layout->addWidget(sidebar_);
  central_layout->addWidget(page_stack_, 1);
  setCentralWidget(central);

  statusBar()->showMessage("ROS 2 Humble  |  总控中心就绪");

  createMenus();

  current_layout_file_ = QString::fromStdString(kDefaultWarehouseLayoutPath);
  last_import_paths_.warehouse_layout_file = kDefaultWarehouseLayoutPath;
  last_import_paths_.roadnet_file = kDefaultRoadnetPath;
  last_import_paths_.bt_task_yaml_file = kDefaultBtTaskYamlPath;
  last_import_paths_.pconfig_private_file = kDefaultPconfigPrivatePath;
  last_import_paths_.rfid_recovery_file = existingPathOrFallback(
    kDefaultRecoveryMapPath,
    ProjectPaths::legacyRfidRecoveryFile().string());
  current_rfid_recovery_file_ = QString::fromStdString(last_import_paths_.rfid_recovery_file);
  const auto default_launch_config = defaultLaunchConfig();
  auto launch_config = default_launch_config;
  std::string launch_error;
  if (!launch_config_codec_.loadFromFile(kDefaultLaunchConfigPath, launch_config, launch_error)) {
    launch_config = default_launch_config;
  }
  launch_config_editor_widget_->setConfig(launch_config);
  parameter_manager_widget_->setDedicatedConfigHandler(
    [this](const std::string & filepath, const std::string & action, std::string & error) {
      if (action == "open") {
        return openDedicatedConfig(filepath, error);
      }
      if (action == "save") {
        return saveDedicatedConfig(filepath, error);
      }
      error = "未知专用配置动作: " + action;
      return false;
    });
  loadDefaultConfigLayout();

  connect(
    passageway_editor_widget_, &PassagewayEditorWidget::exportRequested,
    this, [this]() { exportPassagewayConfig(); });
  connect(
    route_graph_editor_widget_, &RouteGraphEditorWidget::exportRequested,
    this, [this]() { exportRouteGraphFile(); });
  connect(
    route_graph_editor_widget_, &RouteGraphEditorWidget::refreshCurrentFileRequested,
    this, [this]() { refreshRouteGraphCurrentFile(); });
  connect(
    bt_task_editor_widget_, &BtTaskEditorWidget::exportRequested,
    this, [this]() { exportBtTaskFile(); });
  connect(
    bt_task_editor_widget_, &BtTaskEditorWidget::saveCurrentFileRequested,
    this, [this]() { saveBtTaskCurrentFile(); });
  connect(
    bt_task_editor_widget_, &BtTaskEditorWidget::refreshCurrentFileRequested,
    this, [this]() { refreshBtTaskCurrentFile(); });
  connect(
    bt_task_editor_widget_, &BtTaskEditorWidget::loadRequested,
    this, [this](const QString & filepath) { loadBtTaskFile(filepath); });
  connect(
    route_graph_editor_widget_, &RouteGraphEditorWidget::loadRequested,
    this, [this](const QString & filepath) { loadRouteGraphFile(filepath); });
  connect(
    rfid_binding_editor_widget_, &RfidBindingEditorWidget::exportRequested,
    this, [this]() { exportRfidRecoveryFile(); });
  connect(
    rfid_binding_editor_widget_, &RfidBindingEditorWidget::importRequested,
    this, [this]() { importRfidRecoveryFile(); });
  connect(
    rfid_binding_editor_widget_, &RfidBindingEditorWidget::refreshCurrentFileRequested,
    this, [this]() { refreshRfidRecoveryCurrentFile(); });

  connect(page_stack_, &QStackedWidget::currentChanged, this, [this](int) {
    route_graph_editor_widget_->setRfidTags(rfid_binding_editor_widget_->rfidTags());
    const auto route_graph = route_graph_editor_widget_->routeGraph();
    rfid_binding_editor_widget_->setRouteGraph(route_graph);
    bt_task_editor_widget_->setRouteGraph(route_graph);
  });

  setupRos();
}

void MainWindow::createMenus()
{
  auto * file_menu = menuBar()->addMenu("文件");
  auto * tools_menu = menuBar()->addMenu("工具");

  auto * new_action = file_menu->addAction("新建");
  auto * open_action = file_menu->addAction("打开布局");
  auto * save_action = file_menu->addAction("保存布局");
  file_menu->addSeparator();
  auto * import_action = file_menu->addAction("导入旧配置");
  auto * export_action = file_menu->addAction("导出旧配置");

  auto * generate_action = tools_menu->addAction("自动生成BT任务");
  auto * validate_action = tools_menu->addAction("校验当前布局");
  tools_menu->addSeparator();
  auto * save_launch_action = tools_menu->addAction("保存启动配置");
  auto * refresh_launch_action = tools_menu->addAction("刷新启动配置");

  connect(new_action, &QAction::triggered, this, [this]() { createNewLayout(); });
  connect(open_action, &QAction::triggered, this, [this]() { openLayoutFile(); });
  connect(save_action, &QAction::triggered, this, [this]() { saveLayoutFile(); });
  connect(import_action, &QAction::triggered, this, [this]() { importLegacyFiles(); });
  connect(export_action, &QAction::triggered, this, [this]() { exportLegacyFiles(); });
  connect(generate_action, &QAction::triggered, this, [this]() { generateBtTasks(); });
  connect(validate_action, &QAction::triggered, this, [this]() { validateCurrentLayout(); });
  connect(save_launch_action, &QAction::triggered, this, [this]() { exportLaunchConfigFile(); });
  connect(refresh_launch_action, &QAction::triggered, this, [this]() { refreshLaunchConfigCurrentFile(); });
}

void MainWindow::applyLayoutToWidgets(const WarehouseLayout & layout)
{
  passageway_editor_widget_->setPassageways(layout.passageways, layout.warehouse.passageway_yaw);
  route_graph_editor_widget_->setRouteData(layout.route_graph, layout.rfid_tags);
  bt_task_editor_widget_->setRouteGraph(layout.route_graph);
  bt_task_editor_widget_->setTaskTable(layout.bt_task_table);
  rfid_binding_editor_widget_->setRouteGraph(layout.route_graph);
  rfid_binding_editor_widget_->setRfidTags(layout.rfid_tags);
}

WarehouseLayout MainWindow::gatherLayoutFromWidgets() const
{
  WarehouseLayout layout = layout_;
  layout.warehouse.passageway_count = passageway_editor_widget_->passagewayCount();
  layout.warehouse.passageway_yaw = passageway_editor_widget_->passagewayYaw();
  layout.passageways = passageway_editor_widget_->passageways();
  layout.route_graph = route_graph_editor_widget_->routeGraph();
  layout.bt_task_table = bt_task_editor_widget_->taskTable();
  rfid_binding_editor_widget_->setRouteGraph(layout.route_graph);
  layout.rfid_tags = rfid_binding_editor_widget_->rfidTags();
  layout.syncPassagewayCount();
  return layout;
}

void MainWindow::showPage(QWidget * page)
{
  if (!page_stack_ || !page) {
    return;
  }
  const int index = page_stack_->indexOf(page);
  if (index < 0) {
    return;
  }
  page_stack_->setCurrentIndex(index);
  const auto items = sidebar_->findItems("*", Qt::MatchWildcard | Qt::MatchRecursive);
  for (auto * item : items) {
    bool ok = false;
    if (item->data(0, Qt::UserRole).toInt(&ok) == index && ok) {
      sidebar_->setCurrentItem(item);
      return;
    }
  }
}

}  // namespace picker_studio
