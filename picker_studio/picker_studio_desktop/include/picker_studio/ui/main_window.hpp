#pragma once

#include <QMainWindow>
#include <QString>

#include <memory>
#include <rclcpp/rclcpp.hpp>
#include <std_srvs/srv/trigger.hpp>

#include "picker_studio/codec/bt_task_table_codec.hpp"
#include "picker_studio/codec/pconfig_private_codec.hpp"
#include "picker_studio/codec/launch_config_codec.hpp"
#include "picker_studio/codec/route_graph_geojson_codec.hpp"
#include "picker_studio/model/warehouse_layout_model.hpp"
#include "picker_studio/service/bt_task_generation_service.hpp"
#include "picker_studio/service/export_service.hpp"
#include "picker_studio/service/import_service.hpp"
#include "picker_studio/ui/bt_task_editor_widget.hpp"
#include "picker_studio/ui/diagnostics_widget.hpp"
#include "picker_studio/ui/odom_calibration_widget.hpp"
#include "picker_studio/ui/nav_controller_tuner_widget.hpp"
#include "picker_studio/ui/parameter_manager_widget.hpp"
#include "picker_studio/ui/launch_config_editor_widget.hpp"
#include "picker_studio/ui/launch_center_widget.hpp"
#include "picker_studio/ui/passageway_editor_widget.hpp"
#include "picker_studio/ui/rfid_binding_editor_widget.hpp"
#include "picker_studio/ui/rfid_route_point_debug_widget.hpp"
#include "picker_studio/ui/route_graph_editor_widget.hpp"
#include "picker_studio/ui/system_status_widget.hpp"
#include "picker_studio/ui/safety_gateway_widget.hpp"
#include "picker_studio/ui/vehicle_settings_widget.hpp"
#include "picker_studio/ui/ros_adapter.hpp"
#include "picker_studio/validator/warehouse_layout_validator.hpp"

class QStackedWidget;
class QTreeWidget;

namespace picker_studio
{

class MainWindow : public QMainWindow
{
public:
  explicit MainWindow(QWidget * parent = nullptr);
  ~MainWindow() override;

private:
  void createMenus();
  void applyLayoutToWidgets(const WarehouseLayout & layout);
  WarehouseLayout gatherLayoutFromWidgets() const;
  void createNewLayout();
  void openLayoutFile();
  void saveLayoutFile();
  void importLegacyFiles();
  void exportLegacyFiles();
  void exportPassagewayConfig();
  void exportRouteGraphFile();
  void exportBtTaskFile();
  void saveBtTaskCurrentFile();
  void exportRfidRecoveryFile();
  void importRfidRecoveryFile();
  void exportLaunchConfigFile();
  void refreshLaunchConfigCurrentFile();
  void refreshRfidRecoveryCurrentFile();
  void refreshRouteGraphCurrentFile();
  void refreshBtTaskCurrentFile();
  void loadBtTaskFile(const QString & filepath);
  void loadRouteGraphFile(const QString & filepath);
  void generateBtTasks();
  void validateCurrentLayout();
  bool validateLayoutOrNotify(const WarehouseLayout & layout) const;
  void loadDefaultConfigLayout();
  bool openDedicatedConfig(const std::string & filepath, std::string & error);
  bool saveDedicatedConfig(const std::string & filepath, std::string & error);
  void showPage(QWidget * page);
  void setupRos();
  void reloadRfidRecoveryMap();

  WarehouseLayout layout_;
  QString current_layout_file_;
  QString current_rfid_recovery_file_;
  ImportPaths last_import_paths_;

  QTreeWidget * sidebar_{nullptr};
  QStackedWidget * page_stack_{nullptr};
  SystemStatusWidget * system_status_widget_{nullptr};
  LaunchCenterWidget * launch_center_widget_{nullptr};
  VehicleSettingsWidget * vehicle_settings_widget_{nullptr};
  DiagnosticsWidget * diagnostics_widget_{nullptr};
  DiagnosticsWidget * imu_calibration_widget_{nullptr};
  DiagnosticsWidget * weighing_calibration_widget_{nullptr};
  OdomCalibrationWidget * odom_calibration_widget_{nullptr};
  SafetyGatewayWidget * safety_gateway_widget_{nullptr};
  PassagewayEditorWidget * passageway_editor_widget_{nullptr};
  RouteGraphEditorWidget * route_graph_editor_widget_{nullptr};
  BtTaskEditorWidget * bt_task_editor_widget_{nullptr};
  RfidBindingEditorWidget * rfid_binding_editor_widget_{nullptr};
  RfidRoutePointDebugWidget * rfid_route_point_debug_widget_{nullptr};
  NavControllerTunerWidget * nav_controller_tuner_widget_{nullptr};
  ParameterManagerWidget * parameter_manager_widget_{nullptr};
  LaunchConfigEditorWidget * launch_config_editor_widget_{nullptr};

  ImportService import_service_;
  ExportService export_service_;
  BtTaskGenerationService bt_task_generation_service_;
  WarehouseLayoutValidator warehouse_layout_validator_;
  BtTaskTableCodec bt_task_codec_;
  RouteGraphGeoJsonCodec route_graph_codec_;
  PconfigPrivateCodec pconfig_private_codec_;
  LaunchConfigCodec launch_config_codec_;

  std::shared_ptr<RosAdapter> ros_adapter_;
  rclcpp::Client<std_srvs::srv::Trigger>::SharedPtr reload_rfid_client_;
};

}  // namespace picker_studio
