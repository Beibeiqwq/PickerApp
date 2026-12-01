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

MainWindow::~MainWindow()
{}

void MainWindow::setupRos()
{
  if (!ros_adapter_ || !ros_adapter_->available()) {
    return;
  }
  reload_rfid_client_ = ros_adapter_->node()->create_client<std_srvs::srv::Trigger>(
    "/picker_recovery_location/reload_rfid_recovery_map");
}

void MainWindow::reloadRfidRecoveryMap()
{
  if (!reload_rfid_client_) {
    statusBar()->showMessage("RFID恢复点已保存，运行节点未连接，未执行重载", 5000);
    return;
  }
  if (!reload_rfid_client_->wait_for_service(std::chrono::milliseconds(200))) {
    statusBar()->showMessage("RFID恢复点已保存，运行节点未启动，未执行重载", 5000);
    return;
  }
  reload_rfid_client_->async_send_request(
    std::make_shared<std_srvs::srv::Trigger::Request>(),
    [this](rclcpp::Client<std_srvs::srv::Trigger>::SharedFuture future) {
      const auto response = future.get();
      QMetaObject::invokeMethod(this, [this, response]() {
        statusBar()->showMessage(
          response->success ? "RFID恢复点已保存并完成运行节点重载" :
          QString("RFID恢复点已保存，但运行节点重载失败: %1")
          .arg(QString::fromStdString(response->message)), 5000);
      }, Qt::QueuedConnection);
    });
}

}  // namespace picker_studio
