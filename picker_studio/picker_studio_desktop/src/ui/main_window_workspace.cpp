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
namespace ui_detail
{

namespace fs = std::filesystem;

const std::string kDefaultWarehouseLayoutPath = ProjectPaths::warehouseLayoutFile().string();
const std::string kDefaultRoadnetPath = ProjectPaths::roadnetFile().string();
const std::string kDefaultBtTaskYamlPath = ProjectPaths::btTaskFile().string();
const std::string kDefaultPconfigPrivatePath = ProjectPaths::pconfigFile().string();
const std::string kDefaultRecoveryMapPath = ProjectPaths::rfidRecoveryFile().string();
const std::string kDefaultLaunchConfigPath = ProjectPaths::launchConfigFile().string();

QString joinMessages(const std::vector<std::string> & messages)
{
  QString text;
  for (const auto & message : messages) {
    if (!text.isEmpty()) {
      text += '\n';
    }
    text += QString::fromStdString(message);
  }
  return text;
}

std::string existingPathOrFallback(const std::string & preferred, const std::string & fallback)
{
  std::error_code ec;
  return fs::exists(preferred, ec) ? preferred : fallback;
}

bool filenameIs(const std::string & filepath, const std::string & filename)
{
  return fs::path(filepath).filename().string() == filename;
}

PickerCarRoadnetLaunchConfig defaultLaunchConfig()
{
  PickerCarRoadnetLaunchConfig config;
  const auto config_root = ProjectPaths::configRoot();
  config.config_dir = config_root.string();
  config.map_file = (config_root / "nav2_param/map/test1.yaml").string();
  config.nav2_params_file = ProjectPaths::nav2ParamsFile().string();
  config.slam_params_file =
    (config_root / "nav2_param/mapper_params_localization.yaml").string();
  config.roadnet_file = ProjectPaths::roadnetFile().string();
  return config;
}

}  // namespace ui_detail

using namespace ui_detail;

void MainWindow::createNewLayout()
{
  layout_ = makeDefaultWarehouseLayout();
  applyLayoutToWidgets(layout_);
}

void MainWindow::loadDefaultConfigLayout()
{
  WarehouseLayout imported_layout;
  std::string error;
  if (import_service_.importLegacy(last_import_paths_, imported_layout, error)) {
    layout_ = imported_layout;
  } else {
    layout_ = makeDefaultWarehouseLayout();
  }
  BtTaskTableModel bt_tasks;
  std::string bt_error;
  if (bt_task_codec_.loadFromYaml(last_import_paths_.bt_task_yaml_file, bt_tasks, bt_error)) {
    layout_.bt_task_table = std::move(bt_tasks);
  } else {
    statusBar()->showMessage("默认 BT 任务未加载：" + QString::fromStdString(bt_error));
  }
  applyLayoutToWidgets(layout_);
  bt_task_editor_widget_->setCurrentFile(
    QString::fromStdString(last_import_paths_.bt_task_yaml_file));
}

}  // namespace picker_studio
