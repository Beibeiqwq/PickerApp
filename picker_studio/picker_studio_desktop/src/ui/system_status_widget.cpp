#include "picker_studio/ui/system_status_widget.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <vector>

#include <signal.h>
#include <sys/types.h>

#include <QDateTime>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

namespace picker_studio
{

namespace
{

QString timestamp()
{
  return QDateTime::currentDateTime().toString("HH:mm:ss");
}

QString fullTimestamp()
{
  return QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
}

QString goalStatusText(const uint8_t status)
{
  using GoalStatus = action_msgs::msg::GoalStatus;
  switch (status) {
    case GoalStatus::STATUS_ACCEPTED:
      return "已接受";
    case GoalStatus::STATUS_EXECUTING:
      return "执行中";
    case GoalStatus::STATUS_CANCELING:
      return "取消中";
    case GoalStatus::STATUS_SUCCEEDED:
      return "已完成";
    case GoalStatus::STATUS_CANCELED:
      return "已取消";
    case GoalStatus::STATUS_ABORTED:
      return "已中止";
    default:
      return "空闲";
  }
}

QTableWidgetItem * readonlyItem(const QString & text = "-")
{
  auto * item = new QTableWidgetItem(text);
  item->setFlags(item->flags() & ~Qt::ItemIsEditable);
  return item;
}

bool containsNode(const std::set<std::string> & nodes, const std::string & expected)
{
  if (nodes.count(expected) > 0U) {
    return true;
  }
  if (!expected.empty() && expected.front() == '/') {
    return nodes.count(expected.substr(1U)) > 0U;
  }
  return nodes.count("/" + expected) > 0U;
}

bool signalProcessGroup(const qint64 process_id, const int signal)
{
  return process_id > 0 &&
         ::kill(-static_cast<pid_t>(process_id), signal) == 0;
}

}  // namespace

SystemStatusWidget::SystemStatusWidget(
  QWidget * parent, std::shared_ptr<RosAdapter> ros_adapter)
: QWidget(parent), ros_adapter_(std::move(ros_adapter))
{
  if (!ros_adapter_) {
    ros_adapter_ = std::make_shared<RosAdapter>();
  }
  buildUi();
  setupRos();
}

SystemStatusWidget::~SystemStatusWidget()
{
  if (refresh_timer_) {
    refresh_timer_->stop();
  }
  stopManagedProcess(car_process_, "小车");
  stopManagedProcess(arm_process_, "机械臂");
  for (auto * process : {car_process_, arm_process_}) {
    if (process && process->state() != QProcess::NotRunning && !process->waitForFinished(2000)) {
      process->kill();
      process->waitForFinished(1000);
    }
  }
}

void SystemStatusWidget::buildUi()
{
  auto * layout = new QVBoxLayout(this);

  auto * process_group = new QGroupBox("运行入口", this);
  auto * process_layout = new QGridLayout(process_group);
  car_process_label_ = new QLabel("未运行", process_group);
  arm_process_label_ = new QLabel("未运行", process_group);
  car_start_button_ = new QPushButton(process_group);
  car_stop_button_ = new QPushButton(process_group);
  arm_start_button_ = new QPushButton(process_group);
  arm_stop_button_ = new QPushButton(process_group);
  car_start_button_->hide();
  car_stop_button_->hide();
  arm_start_button_->hide();
  arm_stop_button_->hide();
  process_layout->addWidget(new QLabel("小车", process_group), 0, 0);
  process_layout->addWidget(car_process_label_, 0, 1);
  process_layout->addWidget(car_start_button_, 0, 2);
  process_layout->addWidget(car_stop_button_, 0, 3);
  process_layout->addWidget(new QLabel("机械臂", process_group), 1, 0);
  process_layout->addWidget(arm_process_label_, 1, 1);
  process_layout->addWidget(arm_start_button_, 1, 2);
  process_layout->addWidget(arm_stop_button_, 1, 3);
  process_layout->setColumnStretch(1, 1);
  layout->addWidget(process_group);

  auto * tabs = new QTabWidget(this);

  auto * overview_page = new QWidget(tabs);
  auto * overview_layout = new QVBoxLayout(overview_page);
  overall_label_ = new QLabel("整机状态: 等待 ROS 数据", overview_page);
  QFont overall_font = overall_label_->font();
  overall_font.setPointSize(overall_font.pointSize() + 3);
  overall_font.setBold(true);
  overall_label_->setFont(overall_font);
  node_summary_label_ = new QLabel("ROS 节点: 未检测", overview_page);
  overview_layout->addWidget(overall_label_);
  overview_layout->addWidget(node_summary_label_);

  health_table_ = new QTableWidget(overview_page);
  health_table_->setColumnCount(7);
  health_table_->setHorizontalHeaderLabels(
    {"设备", "状态", "最近消息(s)", "丢包率", "最大断连(s)", "消息数", "诊断说明"});
  health_table_->setRowCount(5);
  const QStringList health_names = {"激光雷达", "IMU", "编码器", "电池", "转向"};
  for (int row = 0; row < health_names.size(); ++row) {
    health_table_->setItem(row, 0, readonlyItem(health_names.at(row)));
    for (int column = 1; column < health_table_->columnCount(); ++column) {
      health_table_->setItem(row, column, readonlyItem(column == 1 ? "未知" : "-"));
    }
  }
  health_table_->verticalHeader()->setVisible(false);
  health_table_->setAlternatingRowColors(true);
  health_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  health_table_->setSelectionMode(QAbstractItemView::NoSelection);
  health_table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  overview_layout->addWidget(health_table_);

  telemetry_table_ = new QTableWidget(overview_page);
  telemetry_table_->setColumnCount(4);
  telemetry_table_->setHorizontalHeaderLabels({"实时数据", "状态", "当前值", "更新时间"});
  const std::vector<std::pair<std::string, QString>> telemetry_rows = {
    {"encoder", "驱动轮"}, {"steering", "转向"}, {"battery", "电池"},
    {"front_range", "前测距"}, {"imu", "IMU"}, {"rfid_1", "RFID 1"},
    {"rfid_2", "RFID 2"}, {"weight", "称重"}, {"arm", "机械臂"},
    {"route", "路网导航"},
  };
  telemetry_table_->setRowCount(static_cast<int>(telemetry_rows.size()));
  for (int row = 0; row < static_cast<int>(telemetry_rows.size()); ++row) {
    telemetry_rows_[telemetry_rows[static_cast<std::size_t>(row)].first] = row;
    telemetry_table_->setItem(row, 0, readonlyItem(telemetry_rows[static_cast<std::size_t>(row)].second));
    telemetry_table_->setItem(row, 1, readonlyItem("未知"));
    telemetry_table_->setItem(row, 2, readonlyItem());
    telemetry_table_->setItem(row, 3, readonlyItem());
  }
  telemetry_table_->verticalHeader()->setVisible(false);
  telemetry_table_->setAlternatingRowColors(true);
  telemetry_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  telemetry_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  telemetry_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  telemetry_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  telemetry_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
  telemetry_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  overview_layout->addWidget(telemetry_table_, 1);
  tabs->addTab(overview_page, "设备状态");

  auto * arm_page = new QWidget(tabs);
  auto * arm_layout = new QVBoxLayout(arm_page);
  auto * arm_summary = new QGroupBox("机械臂状态", arm_page);
  auto * arm_summary_layout = new QGridLayout(arm_summary);
  arm_state_label_ = new QLabel("未知", arm_summary);
  arm_diagnostics_label_ = new QLabel("不可用", arm_summary);
  arm_normal_label_ = new QLabel("否", arm_summary);
  arm_faulty_label_ = new QLabel("否", arm_summary);
  arm_name_label_ = new QLabel("-", arm_summary);
  arm_fault_bits_label_ = new QLabel("0x00", arm_summary);
  const std::vector<std::pair<QString, QLabel *>> arm_fields = {
    {"状态", arm_state_label_}, {"诊断", arm_diagnostics_label_},
    {"正常", arm_normal_label_}, {"故障", arm_faulty_label_},
    {"故障臂", arm_name_label_}, {"故障位", arm_fault_bits_label_},
  };
  for (int index = 0; index < static_cast<int>(arm_fields.size()); ++index) {
    const int row = index / 3;
    const int column = (index % 3) * 2;
    arm_summary_layout->addWidget(new QLabel(arm_fields[static_cast<std::size_t>(index)].first, arm_summary), row, column);
    arm_summary_layout->addWidget(arm_fields[static_cast<std::size_t>(index)].second, row, column + 1);
  }
  arm_layout->addWidget(arm_summary);
  arm_detail_table_ = new QTableWidget(arm_page);
  arm_detail_table_->setColumnCount(5);
  arm_detail_table_->setHorizontalHeaderLabels(
    {"执行器", "状态", "故障位", "详情", "最近消息(s)"});
  const QStringList arm_names = {
    "neck_arm", "large_arm", "middle_arm", "small_arm", "axial_arm", "claw_arm",
    "claw_tray", "sliding_table", "claw_tray_range", "claw_inner_range"};
  arm_detail_table_->setRowCount(arm_names.size());
  for (int row = 0; row < arm_names.size(); ++row) {
    arm_detail_table_->setItem(row, 0, readonlyItem(arm_names.at(row)));
    arm_detail_table_->setItem(row, 1, readonlyItem("未知"));
    arm_detail_table_->setItem(row, 2, readonlyItem("0x00"));
    arm_detail_table_->setItem(row, 3, readonlyItem());
    arm_detail_table_->setItem(row, 4, readonlyItem());
  }
  arm_detail_table_->verticalHeader()->setVisible(false);
  arm_detail_table_->setAlternatingRowColors(true);
  arm_detail_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  arm_detail_table_->setSelectionMode(QAbstractItemView::NoSelection);
  arm_detail_table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  arm_layout->removeWidget(arm_summary);
  arm_layout->removeWidget(arm_detail_table_);
  overview_layout->addWidget(arm_summary);
  overview_layout->addWidget(arm_detail_table_, 1);
  arm_page->deleteLater();

  auto * route_page = new QWidget(tabs);
  auto * route_layout = new QVBoxLayout(route_page);
  auto * route_summary = new QGroupBox("路网导航状态", route_page);
  auto * route_grid = new QGridLayout(route_summary);
  route_server_label_ = new QLabel("不可用", route_summary);
  route_state_label_ = new QLabel("未知", route_summary);
  route_stage_label_ = new QLabel("-", route_summary);
  route_message_label_ = new QLabel("-", route_summary);
  route_nodes_label_ = new QLabel("0 -> 0", route_summary);
  route_edge_label_ = new QLabel("0", route_summary);
  route_rerouted_label_ = new QLabel("否", route_summary);
  route_legacy_label_ = new QLabel("-", route_summary);
  route_update_label_ = new QLabel("-", route_summary);
  const std::vector<std::pair<QString, QLabel *>> route_fields = {
    {"Action 服务", route_server_label_}, {"Action 状态", route_state_label_},
    {"阶段", route_stage_label_}, {"节点", route_nodes_label_},
    {"当前边", route_edge_label_}, {"重规划", route_rerouted_label_},
    {"兼容状态", route_legacy_label_}, {"更新时间", route_update_label_},
    {"消息", route_message_label_},
  };
  for (int index = 0; index < static_cast<int>(route_fields.size()); ++index) {
    const int row = index / 2;
    const int column = (index % 2) * 2;
    route_grid->addWidget(new QLabel(route_fields[static_cast<std::size_t>(index)].first, route_summary), row, column);
    route_grid->addWidget(route_fields[static_cast<std::size_t>(index)].second, row, column + 1);
  }
  route_grid->setColumnStretch(1, 1);
  route_grid->setColumnStretch(3, 1);
  route_layout->addWidget(route_summary);
  path_table_ = new QTableWidget(route_page);
  path_table_->setColumnCount(3);
  path_table_->setHorizontalHeaderLabels({"路径", "点数", "更新时间"});
  path_table_->setRowCount(3);
  const QStringList paths = {"planned_path", "follow_path", "reroute_preview"};
  for (int row = 0; row < paths.size(); ++row) {
    path_table_->setItem(row, 0, readonlyItem(paths.at(row)));
    path_table_->setItem(row, 1, readonlyItem("0"));
    path_table_->setItem(row, 2, readonlyItem());
  }
  path_table_->verticalHeader()->setVisible(false);
  path_table_->setAlternatingRowColors(true);
  path_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  path_table_->setSelectionMode(QAbstractItemView::NoSelection);
  path_table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  route_layout->addWidget(path_table_);
  route_layout->addStretch(1);
  tabs->addTab(route_page, "路网导航");

  auto * log_page = new QWidget(tabs);
  auto * log_layout = new QVBoxLayout(log_page);
  log_text_ = new QPlainTextEdit(log_page);
  log_text_->setReadOnly(true);
  log_text_->document()->setMaximumBlockCount(500);
  log_layout->addWidget(log_text_);
  tabs->addTab(log_page, "运行日志");

  layout->addWidget(tabs, 1);

  car_process_ = new QProcess(this);
  arm_process_ = new QProcess(this);
  setupManagedProcess(
    car_process_, "小车", car_process_label_, car_start_button_, car_stop_button_);
  setupManagedProcess(
    arm_process_, "机械臂", arm_process_label_, arm_start_button_, arm_stop_button_);
  updateProcessControls();
}

void SystemStatusWidget::setupManagedProcess(
  QProcess * process, const QString & name, QLabel *, QPushButton *, QPushButton *)
{
  process->setProcessChannelMode(QProcess::MergedChannels);
  connect(process, &QProcess::readyReadStandardOutput, this, [this, process, name]() {
    const QString output = QString::fromLocal8Bit(process->readAllStandardOutput()).trimmed();
    if (!output.isEmpty()) {
      appendLog(name + ": " + output);
    }
  });
  connect(process, &QProcess::stateChanged, this, [this](QProcess::ProcessState) {
    updateProcessControls();
  });
  connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
    [this, name](const int exit_code, QProcess::ExitStatus) {
      appendLog(QString("%1进程已退出，退出码 %2").arg(name).arg(exit_code));
      updateProcessControls();
    });
  connect(process, &QProcess::errorOccurred, this, [this, process, name](QProcess::ProcessError) {
    appendLog(name + "进程错误: " + process->errorString());
    updateProcessControls();
  });
}

void SystemStatusWidget::startCar()
{
  if (car_process_->state() != QProcess::NotRunning ||
    (car_nodes_detected_ && !car_restart_allowed_))
  {
    return;
  }
  car_restart_allowed_ = false;
  appendLog("启动小车: ros2 launch picker_launch picker_car_roadnet.launch.py");
  car_process_->start(
    "/usr/bin/setsid",
    {"ros2", "launch", "picker_launch", "picker_car_roadnet.launch.py"});
}

void SystemStatusWidget::stopCar()
{
  car_restart_allowed_ = car_process_->state() != QProcess::NotRunning;
  stopManagedProcess(car_process_, "小车");
}

void SystemStatusWidget::startArm()
{
  if (arm_process_->state() != QProcess::NotRunning ||
    (arm_node_detected_ && !arm_restart_allowed_))
  {
    return;
  }
  arm_restart_allowed_ = false;
  appendLog("启动机械臂: ros2 run picker_arm_device_cpp picker_arm_device");
  arm_process_->start(
    "/usr/bin/setsid",
    {"ros2", "run", "picker_arm_device_cpp", "picker_arm_device"});
}

void SystemStatusWidget::stopArm()
{
  arm_restart_allowed_ = arm_process_->state() != QProcess::NotRunning;
  stopManagedProcess(arm_process_, "机械臂");
}

void SystemStatusWidget::stopManagedProcess(QProcess * process, const QString & name)
{
  if (!process || process->state() == QProcess::NotRunning) {
    return;
  }
  appendLog("正在停止" + name + "进程");
  const qint64 process_group_id = process->processId();
  if (!signalProcessGroup(process_group_id, SIGTERM)) {
    process->terminate();
  }
  QTimer::singleShot(5000, process, [process, process_group_id]() {
    if (!signalProcessGroup(process_group_id, 0)) {
      return;
    }
    if (!signalProcessGroup(process_group_id, SIGKILL) &&
      process->state() != QProcess::NotRunning &&
      process->processId() == process_group_id)
    {
      process->kill();
    }
  });
}

void SystemStatusWidget::updateProcessControls()
{
  const auto update = [](QProcess * process, const bool nodes_detected,
      const bool restart_allowed, QLabel * label,
      QPushButton * start_button, QPushButton * stop_button) {
      const bool managed = process->state() != QProcess::NotRunning;
      start_button->setEnabled(false);
      stop_button->setEnabled(managed);
      if (process->state() == QProcess::Starting) {
        label->setText("启动中");
      } else if (managed) {
        label->setText("由工程中心启动");
      } else if (nodes_detected && restart_allowed) {
        label->setText("已停止，可重新启动");
      } else if (nodes_detected) {
        label->setText("外部运行中");
      } else {
        label->setText("未运行");
      }
    };
  update(
    car_process_, car_nodes_detected_, car_restart_allowed_,
    car_process_label_, car_start_button_, car_stop_button_);
  update(
    arm_process_, arm_node_detected_, arm_restart_allowed_,
    arm_process_label_, arm_start_button_, arm_stop_button_);
}

void SystemStatusWidget::appendLog(const QString & message)
{
  if (!log_text_ || message.isEmpty()) {
    return;
  }
  log_text_->appendPlainText(QString("[%1] %2").arg(fullTimestamp(), message));
}

void SystemStatusWidget::setupRos()
{
  if (!ros_adapter_ || !ros_adapter_->available()) {
    overall_label_->setText("整机状态: ROS 未运行");
    return;
  }
  node_ = ros_adapter_->node();

  diagnostics_sub_ = node_->create_subscription<diagnostic_msgs::msg::DiagnosticArray>(
    "/diagnostics", rclcpp::QoS(100).best_effort(),
    [this](const diagnostic_msgs::msg::DiagnosticArray::SharedPtr msg) {
      diagnostics_cache_.update(*msg);
      QMetaObject::invokeMethod(this, [this]() { refreshDiagnostics(); }, Qt::QueuedConnection);
    });
  wheel_sub_ = node_->create_subscription<picker_interfaces::msg::DriveWheelFeedback>(
    "/picker_car/wheel_feedback", 10,
    [this](const picker_interfaces::msg::DriveWheelFeedback::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        updateTelemetryRow(
          "encoder", "在线",
          QString("左 %1 mm/s，右 %2 mm/s，计数 %3/%4")
          .arg(msg->left_velocity_mm_s).arg(msg->right_velocity_mm_s)
          .arg(msg->left_encoder).arg(msg->right_encoder));
      }, Qt::QueuedConnection);
    });
  steering_sub_ = node_->create_subscription<picker_interfaces::msg::SteeringFeedback>(
    "/picker_car/steering_feedback", 10,
    [this](const picker_interfaces::msg::SteeringFeedback::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        updateTelemetryRow(
          "steering", msg->valid ? "在线" : "数据异常",
          QString("指令 %1 deg，反馈 %2 deg")
          .arg(msg->command_angle_deg, 0, 'f', 2).arg(msg->feedback_angle_deg, 0, 'f', 2));
      }, Qt::QueuedConnection);
    });
  battery_sub_ = node_->create_subscription<sensor_msgs::msg::BatteryState>(
    "/picker_car/battery_state", 10,
    [this](const sensor_msgs::msg::BatteryState::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        const double percentage = msg->percentage <= 1.0 ? msg->percentage * 100.0 : msg->percentage;
        updateTelemetryRow(
          "battery", "在线",
          QString("%1%，%2 V").arg(percentage, 0, 'f', 1).arg(msg->voltage, 0, 'f', 2));
      }, Qt::QueuedConnection);
    });
  range_sub_ = node_->create_subscription<sensor_msgs::msg::Range>(
    "/picker_car/front_range", 10,
    [this](const sensor_msgs::msg::Range::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        updateTelemetryRow("front_range", "在线", QString("%1 m").arg(msg->range, 0, 'f', 3));
      }, Qt::QueuedConnection);
    });
  imu_sub_ = node_->create_subscription<sensor_msgs::msg::Imu>(
    "/picker_car/imu", 10,
    [this](const sensor_msgs::msg::Imu::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        updateTelemetryRow(
          "imu", "在线", QString("角速度 Z %1 rad/s").arg(msg->angular_velocity.z, 0, 'f', 4));
      }, Qt::QueuedConnection);
    });
  rfid_1_sub_ = node_->create_subscription<std_msgs::msg::String>(
    "/picker_car/rfid_1", 10,
    [this](const std_msgs::msg::String::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        updateTelemetryRow("rfid_1", "在线", QString::fromStdString(msg->data));
      }, Qt::QueuedConnection);
    });
  rfid_2_sub_ = node_->create_subscription<std_msgs::msg::String>(
    "/picker_car/rfid_2", 10,
    [this](const std_msgs::msg::String::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        updateTelemetryRow("rfid_2", "在线", QString::fromStdString(msg->data));
      }, Qt::QueuedConnection);
    });
  weight_sub_ = node_->create_subscription<picker_interfaces::msg::SJ101MWeight>(
    "/picker_car/sj101m_weight", 10,
    [this](const picker_interfaces::msg::SJ101MWeight::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        updateTelemetryRow(
          "weight", msg->valid ? "在线" : "数据异常",
          QString("%1，%2%3").arg(msg->weight, 0, 'f', 2)
          .arg(msg->stable ? "稳定" : "未稳定").arg(msg->overload ? "，过载" : ""));
      }, Qt::QueuedConnection);
    });
  route_status_sub_ = node_->create_subscription<action_msgs::msg::GoalStatusArray>(
    "/road_net_navigate/_action/status", 10,
    [this](const action_msgs::msg::GoalStatusArray::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        const QString state = msg->status_list.empty() ? "空闲" :
          goalStatusText(msg->status_list.back().status);
        route_state_label_->setText(state);
        route_update_label_->setText(fullTimestamp());
        updateTelemetryRow("route", state == "空闲" ? "在线" : "运行中", state);
      }, Qt::QueuedConnection);
    });
  route_feedback_sub_ = node_->create_subscription<RoadNetNavigate::Impl::FeedbackMessage>(
    "/road_net_navigate/_action/feedback", 10,
    [this](const RoadNetNavigate::Impl::FeedbackMessage::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        route_stage_label_->setText(QString::fromStdString(msg->feedback.stage));
        route_message_label_->setText(QString::fromStdString(msg->feedback.message));
        route_nodes_label_->setText(
          QString("%1 -> %2").arg(msg->feedback.last_node_id).arg(msg->feedback.next_node_id));
        route_edge_label_->setText(QString::number(msg->feedback.current_edge_id));
        route_rerouted_label_->setText(msg->feedback.rerouted ? "是" : "否");
        route_update_label_->setText(fullTimestamp());
      }, Qt::QueuedConnection);
    });
  legacy_status_sub_ = node_->create_subscription<std_msgs::msg::String>(
    "/action_feedback", 10,
    [this](const std_msgs::msg::String::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        route_legacy_label_->setText(QString::fromStdString(msg->data));
        route_update_label_->setText(fullTimestamp());
      }, Qt::QueuedConnection);
    });
  planned_path_sub_ = node_->create_subscription<nav_msgs::msg::Path>(
    "/picker_route_bridge/planned_path", 10,
    [this](const nav_msgs::msg::Path::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() { updatePathRow(0, *msg); }, Qt::QueuedConnection);
    });
  follow_path_sub_ = node_->create_subscription<nav_msgs::msg::Path>(
    "/picker_route_bridge/follow_path_path", 10,
    [this](const nav_msgs::msg::Path::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() { updatePathRow(1, *msg); }, Qt::QueuedConnection);
    });
  reroute_path_sub_ = node_->create_subscription<nav_msgs::msg::Path>(
    "/picker_route_bridge/combined_reroute_preview", 10,
    [this](const nav_msgs::msg::Path::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() { updatePathRow(2, *msg); }, Qt::QueuedConnection);
    });
  route_client_ = rclcpp_action::create_client<RoadNetNavigate>(node_, "road_net_navigate");

  refresh_timer_ = new QTimer(this);
  refresh_timer_->setInterval(1000);
  connect(refresh_timer_, &QTimer::timeout, this, [this]() {
    refreshNodeSummary();
    refreshDiagnostics();
  });
  refresh_timer_->start();
}

QString SystemStatusWidget::healthLevelText(const uint8_t level)
{
  switch (level) {
    case diagnostic_msgs::msg::DiagnosticStatus::OK:
      return "正常";
    case diagnostic_msgs::msg::DiagnosticStatus::WARN:
      return "警告";
    case diagnostic_msgs::msg::DiagnosticStatus::ERROR:
      return "故障";
    case diagnostic_msgs::msg::DiagnosticStatus::STALE:
      return "过期";
    default:
      return "未知";
  }
}

void SystemStatusWidget::updateTelemetryRow(
  const std::string & name, const QString & state, const QString & value)
{
  const auto found = telemetry_rows_.find(name);
  if (found == telemetry_rows_.end()) {
    return;
  }
  const int row = found->second;
  telemetry_table_->item(row, 1)->setText(state);
  telemetry_table_->item(row, 2)->setText(value);
  telemetry_table_->item(row, 3)->setText(timestamp());
}

void SystemStatusWidget::refreshDiagnostics()
{
  const auto diagnostics = diagnostics_cache_.snapshot();
  const auto value = [](const picker_diagnostics::Status & status, const std::string & key) {
      for (const auto & item : status.values) if (item.key == key) return QString::fromStdString(item.value);
      return QString("-");
    };
  const std::vector<std::string> names = {"scan", "imu", "encoder", "battery", "steering"};
  for (int row = 0; row < static_cast<int>(names.size()); ++row) {
    const auto status = picker_diagnostics::deviceStatus(diagnostics, names[row]);
    health_table_->item(row, 1)->setText(healthLevelText(status.level));
    const std::vector<std::string> keys = {"age_sec", "loss_rate", "max_disconnect_sec", "total_msgs"};
    for (int col = 2; col < 6; ++col) {
      health_table_->item(row, col)->setText(value(status, keys[col - 2]));
    }
    health_table_->item(row, 6)->setText(QString::fromStdString(status.message));
  }
  const auto arms = picker_diagnostics::armStatuses(diagnostics);
  const auto arm_level = picker_diagnostics::worstLevel(arms);
  const bool arm_ok = arm_level == picker_diagnostics::Status::OK;
  arm_detail_table_->setRowCount(static_cast<int>(arms.size()));
  int row = 0;
  for (const auto & pair : arms) {
    const auto & status = pair.second;
    arm_detail_table_->setItem(row, 0, readonlyItem(QString::fromStdString(pair.first)));
    arm_detail_table_->setItem(row, 1, readonlyItem(healthLevelText(status.level)));
    arm_detail_table_->setItem(row, 2, readonlyItem(value(status, "fault_code")));
    arm_detail_table_->setItem(row, 3, readonlyItem(QString::fromStdString(status.message)));
    arm_detail_table_->setItem(row, 4, readonlyItem(value(status, "feedback_age_sec")));
    ++row;
  }
  arm_diagnostics_label_->setText("/diagnostics");
  arm_state_label_->setText(healthLevelText(arm_level));
  arm_normal_label_->setText(arm_ok ? "是" : "否");
  arm_faulty_label_->setText(arm_level == picker_diagnostics::Status::ERROR ? "是" : "否");
  arm_name_label_->setText(arm_ok ? "normal" : "见诊断列表");
  arm_fault_bits_label_->setText("见诊断列表");
  updateTelemetryRow("arm", healthLevelText(arm_level), "来自 /diagnostics");
  overall_label_->setText("整机状态: " + healthLevelText(picker_diagnostics::worstLevel(diagnostics)));
}

void SystemStatusWidget::refreshNodeSummary()
{
  if (!node_ || !ros_adapter_ || !ros_adapter_->available()) {
    return;
  }
  std::vector<std::string> names;
  try {
    names = node_->get_node_names();
  } catch (const std::exception &) {
    node_summary_label_->setText("ROS 节点: 上下文已关闭");
    return;
  }
  const std::set<std::string> available(names.begin(), names.end());
  const std::vector<std::string> expected = {
    "/picker_car_device_node", "/picker_car_sensor_node", "/picker_odom_node",
    "/controller_server", "/picker_diagnostics", "/diagnostic_aggregator",
    "/picker_status_gateway"};
  int online = 0;
  QStringList missing;
  for (const auto & name : expected) {
    if (containsNode(available, name)) {
      ++online;
    } else {
      missing.push_back(QString::fromStdString(name));
    }
  }
  node_summary_label_->setText(
    QString("ROS 节点: 关键节点 %1/%2 在线%3")
    .arg(online).arg(expected.size())
    .arg(missing.isEmpty() ? "" : "，缺少 " + missing.join(", ")));

  car_nodes_detected_ = std::any_of(expected.begin(), expected.end(), [&](const auto & name) {
    return containsNode(available, name);
  });
  arm_node_detected_ = containsNode(available, "/picker_arm_device_node");
  if (!car_nodes_detected_) {
    car_restart_allowed_ = false;
  }
  if (!arm_node_detected_) {
    arm_restart_allowed_ = false;
  }
  route_server_label_->setText(
    route_client_ && route_client_->action_server_is_ready() ? "可用" : "不可用");
  updateProcessControls();
}

void SystemStatusWidget::updatePathRow(const int row, const nav_msgs::msg::Path & path)
{
  if (row < 0 || row >= path_table_->rowCount()) {
    return;
  }
  path_table_->item(row, 1)->setText(
    QString::number(static_cast<qulonglong>(path.poses.size())));
  path_table_->item(row, 2)->setText(fullTimestamp());
}

}  // namespace picker_studio
