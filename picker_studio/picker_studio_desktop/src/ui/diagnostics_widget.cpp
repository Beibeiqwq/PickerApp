#include "picker_studio/ui/diagnostics_widget.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QSlider>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QDateTime>

#include <tf2/exceptions.h>
#include <yaml-cpp/yaml.h>

#include "../../../common/picker_command_define.h"
#include "picker_studio/service/project_paths.hpp"

namespace picker_studio
{
namespace
{

constexpr char kRecoveryLocationNode[] = "/picker_recovery_location_node";
constexpr int kRequiredStationarySamples = 5;
constexpr double kImuDataTimeoutSec = 1.0;
constexpr double kRadiansToDegrees = 180.0 / 3.14159265358979323846;

double normalizeAngle(const double angle)
{
  return std::atan2(std::sin(angle), std::cos(angle));
}

bool quaternionToYaw(const geometry_msgs::msg::Quaternion & quaternion, double & yaw)
{
  const double norm_squared =
    quaternion.x * quaternion.x + quaternion.y * quaternion.y +
    quaternion.z * quaternion.z + quaternion.w * quaternion.w;
  if (!std::isfinite(norm_squared) || norm_squared < 1e-12) {
    return false;
  }

  const double inverse_norm = 1.0 / std::sqrt(norm_squared);
  const double x = quaternion.x * inverse_norm;
  const double y = quaternion.y * inverse_norm;
  const double z = quaternion.z * inverse_norm;
  const double w = quaternion.w * inverse_norm;
  yaw = std::atan2(
    2.0 * (w * z + x * y),
    1.0 - 2.0 * (y * y + z * z));
  return std::isfinite(yaw);
}

YAML::Node recoveryParameters(const YAML::Node & root)
{
  return root["picker_recovery_location_node"]["ros__parameters"];
}

}  // namespace

DiagnosticsWidget::DiagnosticsWidget(
  QWidget * parent, const Page page, std::shared_ptr<RosAdapter> ros_adapter)
: QWidget(parent), ros_adapter_(std::move(ros_adapter)), page_(page)
{
  if (!ros_adapter_) {
    ros_adapter_ = std::make_shared<RosAdapter>();
  }
  buildUi();
  setupRos();
}

DiagnosticsWidget::~DiagnosticsWidget() = default;

void DiagnosticsWidget::buildUi()
{
  auto * layout = new QVBoxLayout(this);

  auto * sensor_group = new QGroupBox("传感器标定", this);
  sensor_group->setObjectName("imuCalibrationPanel");
  auto * sensor_layout = new QFormLayout(sensor_group);
  imu_value_label_ = new QLabel("等待 IMU 数据", sensor_group);
  auto * imu_row = new QHBoxLayout();
  imu_row->addWidget(imu_value_label_, 1);
  auto * align_imu_button = new QPushButton("对齐到地图", sensor_group);
  align_imu_button->setToolTip("将当前 IMU yaw 对齐到 map→base_link yaw");
  imu_row->addWidget(align_imu_button);
  sensor_layout->addRow("IMU", imu_row);

  auto * recovery_params_row = new QHBoxLayout();
  recovery_params_file_edit_ = new QLineEdit(
    QString::fromStdString(ProjectPaths::recoveryParamsFile().string()), sensor_group);
  auto * browse_recovery_params_button = new QPushButton("选择", sensor_group);
  recovery_params_row->addWidget(recovery_params_file_edit_, 1);
  recovery_params_row->addWidget(browse_recovery_params_button);
  sensor_layout->addRow("恢复参数", recovery_params_row);

  imu_alignment_value_label_ = new QLabel("尚未对齐", sensor_group);
  imu_alignment_value_label_->setWordWrap(true);
  sensor_layout->addRow("对齐状态", imu_alignment_value_label_);

  auto * weigh_group = new QGroupBox("SJ101M 称重调试", this);
  weigh_group->setObjectName("weighingCalibrationPanel");
  auto * weigh_root = new QVBoxLayout(weigh_group);
  auto * weigh_status = new QHBoxLayout();
  weight_connection_label_ = new QLabel("ROS 已启动，等待称重数据", weigh_group);
  auto * test_button = new QPushButton("测试 AT", weigh_group);
  auto * version_button = new QPushButton("查询版本", weigh_group);
  auto * zero_button = new QPushButton("清零", weigh_group);
  auto * read_button = new QPushButton("单次读取", weigh_group);
  weigh_status->addWidget(weight_connection_label_, 1);
  weigh_status->addWidget(test_button);
  weigh_status->addWidget(version_button);
  weigh_status->addWidget(zero_button);
  weigh_status->addWidget(read_button);
  weigh_root->addLayout(weigh_status);

  auto * weigh_columns = new QHBoxLayout();
  auto * weight_group = new QGroupBox("实时重量", weigh_group);
  auto * weight_layout = new QVBoxLayout(weight_group);
  weight_label_ = new QLabel("0.000", weight_group);
  QFont weight_font = weight_label_->font();
  weight_font.setPointSize(30);
  weight_font.setBold(true);
  weight_label_->setFont(weight_font);
  weight_label_->setAlignment(Qt::AlignCenter);
  weight_stable_label_ = new QLabel("稳定状态: --", weight_group);
  weight_overload_label_ = new QLabel("超载状态: --", weight_group);
  weight_mode_label_ = new QLabel("工作模式: 查询模式", weight_group);
  weight_raw_label_ = new QLabel("原始数据: --", weight_group);
  weight_raw_label_->setWordWrap(true);
  weight_layout->addWidget(weight_label_);
  weight_layout->addWidget(weight_stable_label_);
  weight_layout->addWidget(weight_overload_label_);
  weight_layout->addWidget(weight_mode_label_);
  weight_layout->addWidget(weight_raw_label_);
  weigh_columns->addWidget(weight_group, 1);

  auto * action_group = new QGroupBox("常用操作", weigh_group);
  auto * action_layout = new QGridLayout(action_group);
  auto * auto_on_button = new QPushButton("开启自动上传", action_group);
  auto * auto_off_button = new QPushButton("关闭自动上传", action_group);
  auto * auto_query_button = new QPushButton("查询上传模式", action_group);
  auto * ad_button = new QPushButton("查询 AD 内码", action_group);
  action_layout->addWidget(auto_on_button, 0, 0);
  action_layout->addWidget(auto_off_button, 0, 1);
  action_layout->addWidget(auto_query_button, 1, 0);
  action_layout->addWidget(ad_button, 1, 1);
  weigh_columns->addWidget(action_group, 1);
  weigh_root->addLayout(weigh_columns);

  auto * param_group = new QGroupBox("参数设置", weigh_group);
  auto * param_layout = new QGridLayout(param_group);
  filter_combo_ = new QComboBox(param_group);
  openc_combo_ = new QComboBox(param_group);
  speed_combo_ = new QComboBox(param_group);
  times_combo_ = new QComboBox(param_group);
  printx_combo_ = new QComboBox(param_group);
  auto setup_combo = [](QComboBox * combo, const QStringList & texts, const QStringList & values) {
      for (int i = 0; i < texts.size(); ++i) combo->addItem(texts.at(i), values.value(i, texts.at(i)));
    };
  setup_combo(filter_combo_, {"弱", "中", "强"}, {"0", "1", "2"});
  setup_combo(openc_combo_, {"开机不清零", "开机自动清零"}, {"0", "1"});
  setup_combo(speed_combo_, {"10Hz", "40Hz"}, {"0", "1"});
  setup_combo(times_combo_, {"1次/s", "5次/s", "10次/s", "20次/s", "30次/s"}, {"0", "1", "2", "3", "4"});
  setup_combo(printx_combo_, {"0", "1", "2", "3", "4", "5", "6", "7", "8"}, {"0", "1", "2", "3", "4", "5", "6", "7", "8"});
  const auto add_param = [this, param_layout, param_group](int row, const QString & name, QComboBox * combo, const QString & set_cmd, const QString & query_cmd) {
      auto * set_button = new QPushButton("设置", param_group);
      auto * query_button = new QPushButton("查询", param_group);
      param_layout->addWidget(new QLabel(name, param_group), row, 0);
      param_layout->addWidget(combo, row, 1);
      param_layout->addWidget(set_button, row, 2);
      param_layout->addWidget(query_button, row, 3);
      connect(set_button, &QPushButton::clicked, this, [this, combo, set_cmd]() { sendWeighRequest(set_cmd, {currentValue(combo)}); });
      connect(query_button, &QPushButton::clicked, this, [this, query_cmd]() { sendWeighRequest(query_cmd); });
    };
  add_param(0, "滤波等级", filter_combo_, "FILTER", "FILTER?");
  add_param(1, "开机清零", openc_combo_, "OPENC", "OPENC?");
  add_param(2, "采样频率", speed_combo_, "SPEED", "SPEED?");
  add_param(3, "上传速率", times_combo_, "TIMES", "TIMES?");
  add_param(4, "输出协议", printx_combo_, "PRINTX", "PRINTX?");
  weigh_root->addWidget(param_group);

  auto * command_row = new QHBoxLayout();
  weigh_command_combo_ = new QComboBox(weigh_group);
  weigh_command_combo_->addItems({"AT", "VERSION", "WEI", "ZERO", "AD", "CAL?", "CALW", "CAL"});
  weigh_args_edit_ = new QLineEdit(weigh_group);
  weigh_args_edit_->setPlaceholderText("CAL 参数: 满量程,砝码值,x1,x2");
  auto * weigh_button = new QPushButton("执行", weigh_group);
  command_row->addWidget(weigh_command_combo_);
  command_row->addWidget(weigh_args_edit_, 1);
  command_row->addWidget(weigh_button);
  weigh_root->addLayout(command_row);

  auto * cal_group = new QGroupBox("校准", weigh_group);
  auto * cal_layout = new QGridLayout(cal_group);
  cal_full_scale_edit_ = new QLineEdit("010000", cal_group);
  cal_weight_edit_ = new QLineEdit("002000", cal_group);
  cal_x1_combo_ = new QComboBox(cal_group);
  cal_x2_combo_ = new QComboBox(cal_group);
  setup_combo(cal_x1_combo_, {"0", "1", "2", "3"}, {"0", "1", "2", "3"});
  setup_combo(cal_x2_combo_, {"0", "1", "2"}, {"0", "1", "2"});
  auto * cal_set_button = new QPushButton("设置参数并校准零点", cal_group);
  auto * cal_weight_button = new QPushButton("加载砝码完成校准", cal_group);
  auto * cal_query_button = new QPushButton("查询校准参数", cal_group);
  cal_status_label_ = new QLabel("校准状态: --", cal_group);
  cal_feedback_text_ = new QTextEdit(cal_group);
  cal_feedback_text_->setReadOnly(true);
  cal_feedback_text_->setMinimumHeight(80);
  cal_layout->addWidget(new QLabel("满量程", cal_group), 0, 0);
  cal_layout->addWidget(cal_full_scale_edit_, 0, 1);
  cal_layout->addWidget(new QLabel("砝码值", cal_group), 1, 0);
  cal_layout->addWidget(cal_weight_edit_, 1, 1);
  cal_layout->addWidget(new QLabel("精度 x1", cal_group), 2, 0);
  cal_layout->addWidget(cal_x1_combo_, 2, 1);
  cal_layout->addWidget(new QLabel("分度值 x2", cal_group), 3, 0);
  cal_layout->addWidget(cal_x2_combo_, 3, 1);
  cal_layout->addWidget(cal_set_button, 0, 2, 2, 1);
  cal_layout->addWidget(cal_weight_button, 2, 2, 2, 1);
  cal_layout->addWidget(cal_query_button, 0, 3, 2, 1);
  cal_layout->addWidget(cal_status_label_, 2, 3, 1, 1);
  cal_layout->addWidget(cal_feedback_text_, 4, 0, 1, 4);
  weigh_root->addWidget(cal_group);

  auto * log_group = new QGroupBox("称重日志", weigh_group);
  auto * log_layout = new QVBoxLayout(log_group);
  weigh_log_text_ = new QTextEdit(log_group);
  weigh_log_text_->setReadOnly(true);
  auto * clear_log_button = new QPushButton("清空日志", log_group);
  log_layout->addWidget(weigh_log_text_);
  log_layout->addWidget(clear_log_button, 0, Qt::AlignRight);
  weigh_root->addWidget(log_group);
  layout->addWidget(sensor_group);
  layout->addWidget(weigh_group);

  auto * arm_group = new QGroupBox("机械臂维护动作", this);
  arm_group->setObjectName("deviceMaintenancePanel");
  auto * arm_layout = new QVBoxLayout(arm_group);
  chassis_state_label_ = new QLabel("底盘状态: 等待轮速反馈", arm_group);
  arm_state_label_ = new QLabel("机械臂状态: 未检查", arm_group);
  arm_layout->addWidget(chassis_state_label_);
  arm_layout->addWidget(arm_state_label_);
  auto * arm_buttons = new QHBoxLayout();
  auto * home_button = new QPushButton("回到 Home", arm_group);
  auto * init_button = new QPushButton("抓取初始位", arm_group);
  auto * transition_button = new QPushButton("抓取过渡位", arm_group);
  arm_buttons->addWidget(home_button);
  arm_buttons->addWidget(init_button);
  arm_buttons->addWidget(transition_button);
  arm_buttons->addStretch(1);
  arm_layout->addLayout(arm_buttons);
  layout->addWidget(arm_group);

  auto * car_control_group = new QGroupBox("小车控制", this);
  car_control_group->setObjectName("carControlPanel");
  auto * car_control_layout = new QVBoxLayout(car_control_group);
  auto * steering_group = new QGroupBox("转向机构", car_control_group);
  auto * steering_layout = new QGridLayout(steering_group);
  steering_cmd_label_ = new QLabel("指令角度: --", steering_group);
  steering_feedback_label_ = new QLabel("反馈角度: --", steering_group);
  steering_info_label_ = new QLabel("舵机信息: 等待反馈", steering_group);
  steering_info_label_->setWordWrap(true);
  steering_angle_edit_ = new QLineEdit(steering_group);
  steering_angle_edit_->setPlaceholderText("角度 150~210");
  steering_speed_edit_ = new QLineEdit(steering_group);
  steering_speed_edit_->setPlaceholderText("速度 0~1280");
  steering_p_edit_ = new QLineEdit(steering_group);
  steering_i_edit_ = new QLineEdit(steering_group);
  steering_d_edit_ = new QLineEdit(steering_group);
  auto * center_button = new QPushButton("居中归位", steering_group);
  auto * left_turn_button = new QPushButton("左转 1 度", steering_group);
  auto * right_turn_button = new QPushButton("右转 1 度", steering_group);
  auto * turn_to_button = new QPushButton("转动到角度", steering_group);
  auto * set_speed_button = new QPushButton("设置转向速度", steering_group);
  auto * set_pid_button = new QPushButton("设置 PID", steering_group);
  auto * set_middle_button = new QPushButton("当前位置设为舵机中位", steering_group);
  steering_layout->addWidget(steering_cmd_label_, 0, 0, 1, 2);
  steering_layout->addWidget(steering_feedback_label_, 0, 2, 1, 2);
  steering_layout->addWidget(steering_info_label_, 1, 0, 1, 4);
  steering_layout->addWidget(center_button, 2, 0);
  steering_layout->addWidget(left_turn_button, 2, 1);
  steering_layout->addWidget(right_turn_button, 2, 2);
  steering_layout->addWidget(steering_angle_edit_, 2, 3);
  steering_layout->addWidget(turn_to_button, 2, 4);
  steering_layout->addWidget(steering_speed_edit_, 3, 0);
  steering_layout->addWidget(set_speed_button, 3, 1);
  steering_layout->addWidget(steering_p_edit_, 3, 2);
  steering_layout->addWidget(steering_i_edit_, 3, 3);
  steering_layout->addWidget(steering_d_edit_, 3, 4);
  steering_layout->addWidget(set_pid_button, 4, 0, 1, 2);
  steering_layout->addWidget(set_middle_button, 4, 2, 1, 3);
  car_control_layout->addWidget(steering_group);

  auto * wheel_group = new QGroupBox("轮子控制", car_control_group);
  auto * wheel_layout = new QGridLayout(wheel_group);
  left_wheel_speed_slider_ = new QSlider(Qt::Horizontal, wheel_group);
  right_wheel_speed_slider_ = new QSlider(Qt::Horizontal, wheel_group);
  left_wheel_speed_slider_->setRange(-1800, 1800);
  right_wheel_speed_slider_->setRange(-1800, 1800);
  left_wheel_speed_edit_ = new QLineEdit("0", wheel_group);
  right_wheel_speed_edit_ = new QLineEdit("0", wheel_group);
  wheel_feedback_label_ = new QLabel("轮子反馈: 等待反馈", wheel_group);
  auto * set_wheel_speed_button = new QPushButton("设置速度", wheel_group);
  auto * clear_wheel_speed_button = new QPushButton("速度清零", wheel_group);
  auto * brake_button = new QPushButton("刹车", wheel_group);
  auto * lock_button = new QPushButton("锁轴", wheel_group);
  auto * unlock_button = new QPushButton("松轴", wheel_group);
  wheel_layout->addWidget(new QLabel("左轮 mm/s", wheel_group), 0, 0);
  wheel_layout->addWidget(left_wheel_speed_edit_, 0, 1);
  wheel_layout->addWidget(left_wheel_speed_slider_, 0, 2, 1, 3);
  wheel_layout->addWidget(new QLabel("右轮 mm/s", wheel_group), 1, 0);
  wheel_layout->addWidget(right_wheel_speed_edit_, 1, 1);
  wheel_layout->addWidget(right_wheel_speed_slider_, 1, 2, 1, 3);
  wheel_layout->addWidget(wheel_feedback_label_, 2, 0, 1, 5);
  wheel_layout->addWidget(set_wheel_speed_button, 3, 0);
  wheel_layout->addWidget(clear_wheel_speed_button, 3, 1);
  wheel_layout->addWidget(brake_button, 3, 2);
  wheel_layout->addWidget(lock_button, 3, 3);
  wheel_layout->addWidget(unlock_button, 3, 4);
  car_control_layout->addWidget(wheel_group);
  layout->addWidget(car_control_group);

  auto * car_state_group = new QGroupBox("小车设备状态", this);
  auto * car_state_layout = new QGridLayout(car_state_group);
  front_range_label_ = new QLabel("前测距: --", car_state_group);
  rear_range_label_ = new QLabel("后测距: --", car_state_group);
  left_front_range_label_ = new QLabel("左前测距: --", car_state_group);
  left_rear_range_label_ = new QLabel("左后测距: --", car_state_group);
  right_front_range_label_ = new QLabel("右前测距: --", car_state_group);
  right_rear_range_label_ = new QLabel("右后测距: --", car_state_group);
  car_imu_label_ = new QLabel("IMU-z: --", car_state_group);
  car_weigh_label_ = new QLabel("称重: --", car_state_group);
  left_rfid_label_ = new QLabel("左 RFID: --", car_state_group);
  right_rfid_label_ = new QLabel("右 RFID: --", car_state_group);
  car_state_layout->addWidget(front_range_label_, 0, 0);
  car_state_layout->addWidget(rear_range_label_, 0, 1);
  car_state_layout->addWidget(left_front_range_label_, 1, 0);
  car_state_layout->addWidget(left_rear_range_label_, 1, 1);
  car_state_layout->addWidget(right_front_range_label_, 2, 0);
  car_state_layout->addWidget(right_rear_range_label_, 2, 1);
  car_state_layout->addWidget(car_imu_label_, 3, 0);
  car_state_layout->addWidget(car_weigh_label_, 3, 1);
  car_state_layout->addWidget(left_rfid_label_, 4, 0);
  car_state_layout->addWidget(right_rfid_label_, 4, 1);
  wheel_status_text_ = new QTextEdit(car_state_group);
  wheel_status_text_->setReadOnly(true);
  wheel_status_text_->setMinimumHeight(250);
  battery_status_text_ = new QTextEdit(car_state_group);
  battery_status_text_->setReadOnly(true);
  battery_status_text_->setMinimumHeight(250);
  car_state_layout->addWidget(new QLabel("轮子状态", car_state_group), 5, 0);
  car_state_layout->addWidget(new QLabel("电池信息", car_state_group), 5, 1);
  car_state_layout->addWidget(wheel_status_text_, 6, 0);
  car_state_layout->addWidget(battery_status_text_, 6, 1);
  layout->addWidget(car_state_group);

  status_label_ = new QLabel("诊断状态: 就绪", this);
  status_label_->setWordWrap(true);
  layout->addWidget(status_label_);
  layout->addStretch(1);

  if (page_ != Page::Imu) sensor_group->hide();
  if (page_ != Page::Weighing) weigh_group->hide();
  if (page_ != Page::Device) arm_group->hide();
  if (page_ != Page::Device) {
    car_control_group->hide();
    car_state_group->hide();
  }

  connect(left_wheel_speed_slider_, &QSlider::valueChanged, this, [this](const int value) {
    left_wheel_speed_edit_->setText(QString::number(value));
  });
  connect(right_wheel_speed_slider_, &QSlider::valueChanged, this, [this](const int value) {
    right_wheel_speed_edit_->setText(QString::number(value));
  });
  connect(left_wheel_speed_edit_, &QLineEdit::textChanged, this, [this](const QString & text) {
    bool ok = false;
    const int value = text.toInt(&ok);
    if (ok && value >= -1800 && value <= 1800) left_wheel_speed_slider_->setValue(value);
  });
  connect(right_wheel_speed_edit_, &QLineEdit::textChanged, this, [this](const QString & text) {
    bool ok = false;
    const int value = text.toInt(&ok);
    if (ok && value >= -1800 && value <= 1800) right_wheel_speed_slider_->setValue(value);
  });
  connect(set_wheel_speed_button, &QPushButton::clicked, this, [this]() {
    bool left_ok = false;
    bool right_ok = false;
    const int left = left_wheel_speed_edit_->text().toInt(&left_ok);
    const int right = right_wheel_speed_edit_->text().toInt(&right_ok);
    if (!left_ok || !right_ok || std::abs(left) > 1800 || std::abs(right) > 1800) {
      QMessageBox::warning(this, "速度无效", "左右轮速度范围为 -1800 到 1800 mm/s");
      return;
    }
    sendWheelCommand(left, right);
  });
  connect(clear_wheel_speed_button, &QPushButton::clicked, this, [this]() {
    left_wheel_speed_slider_->setValue(0);
    right_wheel_speed_slider_->setValue(0);
    sendWheelCommand(0.0, 0.0);
  });
  connect(brake_button, &QPushButton::clicked, this, [this]() {
    sendWheelCommand(static_cast<double>(0xFFFF5000U), 0.0);
  });
  connect(lock_button, &QPushButton::clicked, this, [this]() {
    sendWheelCommand(static_cast<double>(0xFFFF5001U), 0.0);
  });
  connect(unlock_button, &QPushButton::clicked, this, [this]() {
    sendWheelCommand(static_cast<double>(0xFFFF5002U), 0.0);
  });
  connect(center_button, &QPushButton::clicked, this, [this]() { sendSteeringCommand(1240); });
  connect(left_turn_button, &QPushButton::clicked, this, [this]() { sendSteeringCommand(1241, 1.0); });
  connect(right_turn_button, &QPushButton::clicked, this, [this]() { sendSteeringCommand(1242, 1.0); });
  connect(turn_to_button, &QPushButton::clicked, this, [this]() {
    bool ok = false;
    const int angle = steering_angle_edit_->text().toInt(&ok);
    if (!ok || angle < 150 || angle > 210) {
      QMessageBox::warning(this, "角度无效", "转向角度范围为 150 到 210 度");
      return;
    }
    sendSteeringCommand(1243, angle);
  });
  connect(set_speed_button, &QPushButton::clicked, this, [this]() {
    bool ok = false;
    const int speed = steering_speed_edit_->text().toInt(&ok);
    if (!ok || speed < 0 || speed > 1280) {
      QMessageBox::warning(this, "速度无效", "转向速度范围为 0 到 1280");
      return;
    }
    sendSteeringCommand(1244, speed);
  });
  connect(set_pid_button, &QPushButton::clicked, this, [this]() {
    bool p_ok = false;
    bool i_ok = false;
    bool d_ok = false;
    const int p = steering_p_edit_->text().toInt(&p_ok);
    const int i = steering_i_edit_->text().toInt(&i_ok);
    const int d = steering_d_edit_->text().toInt(&d_ok);
    if (!p_ok || !i_ok || !d_ok || p < 0 || i < 0 || d < 0 ||
      p > 65535 || i > 65535 || d > 65535)
    {
      QMessageBox::warning(this, "PID 无效", "P、I、D 必须是 0 到 65535 的整数");
      return;
    }
    sendSteeringCommand(1245, p, i, d);
  });
  connect(set_middle_button, &QPushButton::clicked, this, [this]() { sendSteeringCommand(1246); });

  connect(align_imu_button, &QPushButton::clicked, this, [this]() { alignImuToMap(); });
  connect(
    browse_recovery_params_button, &QPushButton::clicked, this,
    [this]() {
      const QString file = QFileDialog::getOpenFileName(
        this, "选择 RFID 恢复参数", recovery_params_file_edit_->text(), "YAML (*.yaml *.yml)");
      if (!file.isEmpty()) {
        recovery_params_file_edit_->setText(file);
      }
    });
  connect(weigh_button, &QPushButton::clicked, this, [this]() { sendWeighCommand(); });
  connect(test_button, &QPushButton::clicked, this, [this]() { sendWeighRequest("AT"); });
  connect(version_button, &QPushButton::clicked, this, [this]() { sendWeighRequest("VERSION"); });
  connect(zero_button, &QPushButton::clicked, this, [this]() { sendWeighRequest("ZERO", {}, true); });
  connect(read_button, &QPushButton::clicked, this, [this]() { sendWeighRequest("WEI"); });
  connect(auto_on_button, &QPushButton::clicked, this, [this]() {
    weight_mode_label_->setText("工作模式: 自动上传模式");
    sendWeighRequest("AUTO", {"1"});
  });
  connect(auto_off_button, &QPushButton::clicked, this, [this]() {
    weight_mode_label_->setText("工作模式: 查询模式");
    sendWeighRequest("AUTO", {"0"});
  });
  connect(auto_query_button, &QPushButton::clicked, this, [this]() { sendWeighRequest("AUTO?"); });
  connect(ad_button, &QPushButton::clicked, this, [this]() { sendWeighRequest("AD"); });
  connect(clear_log_button, &QPushButton::clicked, weigh_log_text_, &QTextEdit::clear);
  connect(cal_set_button, &QPushButton::clicked, this, [this]() {
    const QString full_scale = cal_full_scale_edit_->text().trimmed();
    const QString cal_weight = cal_weight_edit_->text().trimmed();
    if (full_scale.isEmpty() || cal_weight.isEmpty()) {
      QMessageBox::warning(this, "校准参数错误", "满量程和砝码值不能为空");
      return;
    }
    sendWeighRequest("CAL", {full_scale, cal_weight, currentValue(cal_x1_combo_), currentValue(cal_x2_combo_)}, true);
  });
  connect(cal_weight_button, &QPushButton::clicked, this, [this]() { sendWeighRequest("CALW", {}, true); });
  connect(cal_query_button, &QPushButton::clicked, this, [this]() { sendWeighRequest("CAL?"); });
  connect(home_button, &QPushButton::clicked, this, [this]() {
    sendArmMove(PICKER_ARM_COMMAND_move_to_home, "回到 Home");
  });
  connect(init_button, &QPushButton::clicked, this, [this]() {
    sendArmMove(PICKER_ARM_COMMAND_move_to_grab_init_position, "移动到抓取初始位");
  });
  connect(transition_button, &QPushButton::clicked, this, [this]() {
    sendArmMove(PICKER_ARM_COMMAND_move_to_grab_transition_position, "移动到抓取过渡位");
  });
}

void DiagnosticsWidget::setupRos()
{
  if (!ros_adapter_ || !ros_adapter_->available()) {
    setStatus("ROS 未运行");
    return;
  }
  node_ = ros_adapter_->node();
  tf_buffer_ = std::make_unique<tf2_ros::Buffer>(node_->get_clock());
  tf_listener_ = std::make_unique<tf2_ros::TransformListener>(*tf_buffer_, node_, false);

  imu_sub_ = node_->create_subscription<sensor_msgs::msg::Imu>(
    "/picker_car/imu", 10,
    [this](const sensor_msgs::msg::Imu::SharedPtr msg) {
      double yaw = 0.0;
      const bool valid = msg->orientation_covariance[0] >= 0.0 &&
        quaternionToYaw(msg->orientation, yaw);
      latest_imu_valid_ = valid;
      if (valid) {
        latest_imu_yaw_ = yaw;
        latest_imu_time_ns_ = node_->now().nanoseconds();
      }
      QMetaObject::invokeMethod(this, [this, msg, valid, yaw]() {
        imu_value_label_->setText(
          valid ?
          QString("yaw %1 rad (%2°)，角速度 Z %3 rad/s，加速度 X/Y %4/%5 m/s²")
          .arg(yaw, 0, 'f', 4)
          .arg(yaw * kRadiansToDegrees, 0, 'f', 1)
          .arg(msg->angular_velocity.z, 0, 'f', 5)
          .arg(msg->linear_acceleration.x, 0, 'f', 3)
          .arg(msg->linear_acceleration.y, 0, 'f', 3) :
          "IMU orientation 无效");
        if (page_ == Page::Device) {
          car_imu_label_->setText(QString("IMU-z: %1").arg(msg->orientation.z, 0, 'f', 3));
        }
      }, Qt::QueuedConnection);
    });

  if (page_ == Page::Device) {
    wheel_cmd_pub_ = node_->create_publisher<std_msgs::msg::Float64MultiArray>(
      "/picker_car/wheel_cmd", 10);
    steering_cmd_pub_ = node_->create_publisher<std_msgs::msg::Float64MultiArray>(
      "/picker_car/steering_cmd", 10);
    wheel_feedback_sub_ = node_->create_subscription<std_msgs::msg::Float64MultiArray>(
      "/picker_car/wheel_value", 10,
      [this](const std_msgs::msg::Float64MultiArray::SharedPtr msg) {
        if (msg->data.size() < 17) return;
        const QString text = QString(
          "电机1编码器: %1\n电机2编码器: %2\n电机1速度: %3\n电机2速度: %4\n"
          "电机1电流: %5\n电机2电流: %6\n时间戳: %7\n电压: %8\n"
          "电机1状态: %9\n电机2状态: %10\n错误类型: %11")
          .arg(msg->data[0], 0, 'f', 0).arg(msg->data[1], 0, 'f', 0)
          .arg(msg->data[2], 0, 'f', 0).arg(msg->data[3], 0, 'f', 0)
          .arg(msg->data[4], 0, 'f', 0).arg(msg->data[5], 0, 'f', 0)
          .arg(msg->data[9], 0, 'f', 0).arg(msg->data[10], 0, 'f', 0)
          .arg(msg->data[14], 0, 'f', 0).arg(msg->data[15], 0, 'f', 0)
          .arg(msg->data[16], 0, 'f', 0);
        QMetaObject::invokeMethod(this, [this, text]() {
          wheel_status_text_->setPlainText(text);
        }, Qt::QueuedConnection);
      });
    steering_feedback_sub_ = node_->create_subscription<std_msgs::msg::Float64MultiArray>(
      "/picker_car/steering_value", 10,
      [this](const std_msgs::msg::Float64MultiArray::SharedPtr msg) {
        if (msg->data.empty()) return;
        if (msg->data[0] == 1.0 && msg->data.size() >= 3) {
          const double command = msg->data[1];
          const double feedback = msg->data[2];
          QMetaObject::invokeMethod(this, [this, command, feedback]() {
            steering_cmd_label_->setText(QString("指令角度: %1°").arg(command, 0, 'f', 2));
            steering_feedback_label_->setText(QString("反馈角度: %1°").arg(feedback, 0, 'f', 2));
          }, Qt::QueuedConnection);
        } else if (msg->data[0] == 2.0 && msg->data.size() >= 9) {
          const auto data = msg->data;
          QMetaObject::invokeMethod(this, [this, data]() {
            steering_info_label_->setText(QString(
              "舵机 ID: %1，速度: %2，归位角: %3°，范围: %4~%5°，PID: %6 / %7 / %8")
              .arg(data[1], 0, 'f', 0).arg(data[2], 0, 'f', 0)
              .arg(data[3], 0, 'f', 2).arg(data[4], 0, 'f', 2)
              .arg(data[5], 0, 'f', 2).arg(data[6], 0, 'f', 0)
              .arg(data[7], 0, 'f', 0).arg(data[8], 0, 'f', 0));
            steering_speed_edit_->setText(QString::number(data[2], 'f', 0));
            steering_p_edit_->setText(QString::number(data[6], 'f', 0));
            steering_i_edit_->setText(QString::number(data[7], 'f', 0));
            steering_d_edit_->setText(QString::number(data[8], 'f', 0));
          }, Qt::QueuedConnection);
        }
      });

    const auto subscribe_range = [this](
      const std::string & topic, QLabel * label, const QString & name) {
        return node_->create_subscription<sensor_msgs::msg::Range>(
          topic, 10, [this, label, name](const sensor_msgs::msg::Range::SharedPtr msg) {
            const QString text = QString("%1: %2 m").arg(name).arg(msg->range, 0, 'f', 3);
            QMetaObject::invokeMethod(this, [label, text]() { label->setText(text); },
              Qt::QueuedConnection);
          });
      };
    front_range_sub_ = subscribe_range("/picker_car/front_range", front_range_label_, "前测距");
    rear_range_sub_ = subscribe_range("/picker_car/rear_range", rear_range_label_, "后测距");
    left_front_range_sub_ = subscribe_range(
      "/picker_car/left_front_range", left_front_range_label_, "左前测距");
    left_rear_range_sub_ = subscribe_range(
      "/picker_car/left_rear_range", left_rear_range_label_, "左后测距");
    right_front_range_sub_ = subscribe_range(
      "/picker_car/right_front_range", right_front_range_label_, "右前测距");
    right_rear_range_sub_ = subscribe_range(
      "/picker_car/right_rear_range", right_rear_range_label_, "右后测距");
    car_weigh_sub_ = node_->create_subscription<std_msgs::msg::Float32>(
      "/picker_car/weigh", 10, [this](const std_msgs::msg::Float32::SharedPtr msg) {
        const QString text = msg->data < 0.0F ?
          QString("称重: 未稳定 %1").arg(-msg->data, 0, 'f', 3) :
          QString("称重: 稳定 %1").arg(msg->data, 0, 'f', 3);
        QMetaObject::invokeMethod(this, [this, text]() { car_weigh_label_->setText(text); },
          Qt::QueuedConnection);
      });
    battery_sub_ = node_->create_subscription<sensor_msgs::msg::BatteryState>(
      "/picker_car/battery_state", 10,
      [this](const sensor_msgs::msg::BatteryState::SharedPtr msg) {
        const QString text = QString(
          "电压: %1 V\n温度: %2 °C\n电流: %3 A\n剩余容量: %4\n标称容量: %5\n"
          "电量百分比: %6%\n充放电状态: %7\n健康状态: %8")
          .arg(msg->voltage, 0, 'f', 2).arg(msg->temperature, 0, 'f', 2)
          .arg(msg->current, 0, 'f', 2).arg(msg->charge, 0, 'f', 2)
          .arg(msg->capacity, 0, 'f', 2).arg(msg->percentage * 100.0F, 0, 'f', 1)
          .arg(msg->power_supply_status).arg(msg->power_supply_health);
        QMetaObject::invokeMethod(this, [this, text]() {
          battery_status_text_->setPlainText(text);
        }, Qt::QueuedConnection);
      });
    left_rfid_sub_ = node_->create_subscription<std_msgs::msg::String>(
      "/picker_car/rfid_left", 10, [this](const std_msgs::msg::String::SharedPtr msg) {
        const QString text = "左 RFID: " + QString::fromStdString(msg->data);
        QMetaObject::invokeMethod(this, [this, text]() { left_rfid_label_->setText(text); },
          Qt::QueuedConnection);
      });
    right_rfid_sub_ = node_->create_subscription<std_msgs::msg::String>(
      "/picker_car/rfid_right", 10, [this](const std_msgs::msg::String::SharedPtr msg) {
        const QString text = "右 RFID: " + QString::fromStdString(msg->data);
        QMetaObject::invokeMethod(this, [this, text]() { right_rfid_label_->setText(text); },
          Qt::QueuedConnection);
      });
  }
  weight_sub_ = node_->create_subscription<picker_interfaces::msg::SJ101MWeight>(
    "/picker_car/sj101m_weight", 10,
    [this](const picker_interfaces::msg::SJ101MWeight::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        weight_connection_label_->setText("ROS 已连接，正在接收称重数据");
        weight_label_->setText(QString::number(msg->weight, 'f', 3));
        weight_stable_label_->setText(QString("稳定状态: %1").arg(msg->stable ? "稳定" : "不稳定"));
        weight_overload_label_->setText(QString("超载状态: %1").arg(msg->overload ? "超载" : "正常"));
        weight_raw_label_->setText(QString("原始数据: %1").arg(QString::fromStdString(msg->raw)));
        if (!msg->valid) appendWeighLog("WARN: 收到无效重量帧");
      }, Qt::QueuedConnection);
    });
  weigh_log_sub_ = node_->create_subscription<std_msgs::msg::String>(
    "/picker_car/sj101m_log", 50,
    [this](const std_msgs::msg::String::SharedPtr msg) {
      QMetaObject::invokeMethod(this, [this, msg]() {
        appendWeighLog(QString::fromStdString(msg->data));
      }, Qt::QueuedConnection);
    });
  wheel_sub_ = node_->create_subscription<picker_interfaces::msg::DriveWheelFeedback>(
    "/picker_car/wheel_feedback", 10,
    [this](const picker_interfaces::msg::DriveWheelFeedback::SharedPtr msg) {
      const bool stopped = std::abs(msg->left_velocity_mm_s) <= 5 &&
        std::abs(msg->right_velocity_mm_s) <= 5;
      stationary_samples_ = stopped ? std::min(stationary_samples_.load() + 1, 20) : 0;
      QMetaObject::invokeMethod(this, [this, msg, stopped]() {
        chassis_state_label_->setText(
          QString("底盘状态: %1，左/右轮 %2/%3 mm/s")
          .arg(stopped ? "静止" : "运动中")
          .arg(msg->left_velocity_mm_s).arg(msg->right_velocity_mm_s));
        if (page_ == Page::Device) {
          wheel_feedback_label_->setText(QString("轮子反馈: 左 %1 / 右 %2 mm/s")
            .arg(msg->left_velocity_mm_s).arg(msg->right_velocity_mm_s));
        }
      }, Qt::QueuedConnection);
    });
  route_status_sub_ = node_->create_subscription<action_msgs::msg::GoalStatusArray>(
    "/road_net_navigate/_action/status", 10,
    [this](const action_msgs::msg::GoalStatusArray::SharedPtr msg) {
      route_active_ = actionIsActive(*msg);
    });
  arm_move_status_sub_ = node_->create_subscription<action_msgs::msg::GoalStatusArray>(
    "/arm_move/_action/status", 10,
    [this](const action_msgs::msg::GoalStatusArray::SharedPtr msg) {
      arm_move_active_ = actionIsActive(*msg);
    });
  arm_grab_status_sub_ = node_->create_subscription<action_msgs::msg::GoalStatusArray>(
    "/arm_grab/_action/status", 10,
    [this](const action_msgs::msg::GoalStatusArray::SharedPtr msg) {
      arm_grab_active_ = actionIsActive(*msg);
    });

  align_imu_client_ = node_->create_client<std_srvs::srv::Trigger>(
    "/picker_recovery_location/calibrate_imu_yaw");
  get_imu_offset_client_ = node_->create_client<rcl_interfaces::srv::GetParameters>(
    std::string(kRecoveryLocationNode) + "/get_parameters");
  weigh_client_ = node_->create_client<picker_interfaces::srv::SJ101MCommand>(
    "/picker_car/sj101m_command");
  diagnostics_sub_ = node_->create_subscription<diagnostic_msgs::msg::DiagnosticArray>(
    "/diagnostics", rclcpp::QoS(100).best_effort(),
    [this](diagnostic_msgs::msg::DiagnosticArray::ConstSharedPtr msg) {
      diagnostics_cache_.update(*msg);
    });
  arm_move_client_ = rclcpp_action::create_client<PickerArmMove>(node_, "arm_move");

}

void DiagnosticsWidget::sendWheelCommand(const double left_speed, const double right_speed)
{
  if (!wheel_cmd_pub_) {
    setStatus("小车轮子命令发布器不可用");
    return;
  }
  std_msgs::msg::Float64MultiArray message;
  message.data = {1001.0, left_speed, right_speed};
  wheel_cmd_pub_->publish(message);
}

void DiagnosticsWidget::sendSteeringCommand(
  const int command, const double p1, const double p2, const double p3)
{
  if (!steering_cmd_pub_) {
    setStatus("小车转向命令发布器不可用");
    return;
  }
  std_msgs::msg::Float64MultiArray message;
  message.data = {static_cast<double>(command), p1};
  if (command == 1245) {
    message.data.push_back(p2);
    message.data.push_back(p3);
  }
  steering_cmd_pub_->publish(message);
}

bool DiagnosticsWidget::actionIsActive(const action_msgs::msg::GoalStatusArray & status)
{
  return std::any_of(status.status_list.begin(), status.status_list.end(), [](const auto & item) {
    return item.status == action_msgs::msg::GoalStatus::STATUS_ACCEPTED ||
           item.status == action_msgs::msg::GoalStatus::STATUS_EXECUTING ||
           item.status == action_msgs::msg::GoalStatus::STATUS_CANCELING;
  });
}

void DiagnosticsWidget::setStatus(const QString & text)
{
  status_label_->setText("诊断状态: " + text);
}

bool DiagnosticsWidget::lookupCurrentMapYaw(double & yaw, QString & error) const
{
  if (!tf_buffer_) {
    error = "TF 尚未初始化";
    return false;
  }

  std::string map_frame = "map";
  std::string base_frame = "base_link";
  try {
    const YAML::Node root = YAML::LoadFile(recovery_params_file_edit_->text().toStdString());
    const YAML::Node parameters = recoveryParameters(root);
    if (!parameters || !parameters.IsMap()) {
      error = "恢复参数文件缺少 picker_recovery_location_node.ros__parameters";
      return false;
    }
    if (parameters["map_frame"]) {
      map_frame = parameters["map_frame"].as<std::string>();
    }
    if (parameters["base_frame"]) {
      base_frame = parameters["base_frame"].as<std::string>();
    }
  } catch (const std::exception & ex) {
    error = QString("读取恢复参数失败: %1").arg(ex.what());
    return false;
  }

  try {
    const auto transform = tf_buffer_->lookupTransform(
      map_frame, base_frame, tf2::TimePointZero, tf2::durationFromSec(0.2));
    if (!quaternionToYaw(transform.transform.rotation, yaw)) {
      error = "map 到 base_link 的 TF 四元数无效";
      return false;
    }
    return true;
  } catch (const tf2::TransformException & ex) {
    error = QString("查询 %1→%2 TF 失败: %3")
      .arg(QString::fromStdString(map_frame))
      .arg(QString::fromStdString(base_frame))
      .arg(ex.what());
    return false;
  }
}

bool DiagnosticsWidget::saveImuYawOffset(const double offset, QString & error) const
{
  namespace fs = std::filesystem;

  const fs::path target(recovery_params_file_edit_->text().trimmed().toStdString());
  if (target.empty()) {
    error = "恢复参数文件路径为空";
    return false;
  }
  const fs::path temporary = target.string() + ".tmp";

  try {
    YAML::Node root = YAML::LoadFile(target.string());
    YAML::Node parameters = recoveryParameters(root);
    if (!parameters || !parameters.IsMap()) {
      error = "恢复参数文件缺少 picker_recovery_location_node.ros__parameters";
      return false;
    }
    parameters["imu_yaw_offset"] = offset;

    YAML::Emitter output;
    output.SetDoublePrecision(12);
    output << root;
    if (!output.good()) {
      error = QString("生成 YAML 失败: %1").arg(output.GetLastError().c_str());
      return false;
    }

    std::ofstream stream(temporary, std::ios::out | std::ios::trunc);
    stream << output.c_str() << '\n';
    stream.close();
    if (!stream) {
      error = "写入临时参数文件失败";
      std::error_code remove_error;
      fs::remove(temporary, remove_error);
      return false;
    }

    std::error_code rename_error;
    fs::rename(temporary, target, rename_error);
    if (rename_error) {
      error = QString("替换恢复参数文件失败: %1").arg(rename_error.message().c_str());
      std::error_code remove_error;
      fs::remove(temporary, remove_error);
      return false;
    }
    return true;
  } catch (const std::exception & ex) {
    error = QString("保存恢复参数失败: %1").arg(ex.what());
    std::error_code remove_error;
    fs::remove(temporary, remove_error);
    return false;
  }
}

void DiagnosticsWidget::alignImuToMap()
{
  if (!node_) {
    setStatus("ROS 诊断节点不可用");
    return;
  }
  if (route_active_.load() || arm_move_active_.load() || arm_grab_active_.load()) {
    QMessageBox::warning(this, "无法对齐 IMU", "当前存在导航、抓取或机械臂运动任务");
    return;
  }
  if (!latest_imu_valid_.load()) {
    QMessageBox::warning(this, "无法对齐 IMU", "尚未收到有效的 IMU orientation");
    return;
  }
  const int64_t imu_age_ns = node_->now().nanoseconds() - latest_imu_time_ns_.load();
  if (imu_age_ns < 0 || imu_age_ns > static_cast<int64_t>(kImuDataTimeoutSec * 1e9)) {
    QMessageBox::warning(this, "无法对齐 IMU", "IMU orientation 已超时");
    return;
  }
  if (!align_imu_client_ || !align_imu_client_->service_is_ready()) {
    setStatus("RFID 恢复节点的 IMU 对齐服务不可用");
    return;
  }

  double map_yaw = 0.0;
  QString lookup_error;
  if (!lookupCurrentMapYaw(map_yaw, lookup_error)) {
    QMessageBox::warning(this, "无法对齐 IMU", lookup_error);
    return;
  }
  const double imu_yaw = latest_imu_yaw_.load();
  const double offset = normalizeAngle(map_yaw - imu_yaw);

  const QString prompt = QString(
    "请确认已在地图中设置车辆的真实位置和朝向。\n\n"
    "地图 yaw: %1°\n当前 IMU yaw: %2°\n待写入偏置: %3°\n\n是否执行对齐？")
    .arg(map_yaw * kRadiansToDegrees, 0, 'f', 2)
    .arg(imu_yaw * kRadiansToDegrees, 0, 'f', 2)
    .arg(offset * kRadiansToDegrees, 0, 'f', 2);
  if (QMessageBox::question(
      this, "确认 IMU 地图对齐", prompt,
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
  {
    return;
  }

  imu_alignment_value_label_->setText(
    QString("正在对齐：地图 %1°，IMU %2°，偏置 %3°")
    .arg(map_yaw * kRadiansToDegrees, 0, 'f', 2)
    .arg(imu_yaw * kRadiansToDegrees, 0, 'f', 2)
    .arg(offset * kRadiansToDegrees, 0, 'f', 2));
  setStatus("正在将当前 IMU yaw 对齐到地图 yaw");

  align_imu_client_->async_send_request(
    std::make_shared<std_srvs::srv::Trigger::Request>(),
    [this, map_yaw, imu_yaw](
      rclcpp::Client<std_srvs::srv::Trigger>::SharedFuture future)
    {
      const auto response = future.get();
      if (!response->success) {
        QMetaObject::invokeMethod(this, [this, response]() {
          imu_alignment_value_label_->setText("对齐失败");
          setStatus("IMU 对齐失败: " + QString::fromStdString(response->message));
        }, Qt::QueuedConnection);
        return;
      }
      if (!get_imu_offset_client_ ||
        !get_imu_offset_client_->wait_for_service(std::chrono::seconds(2))) {
        QMetaObject::invokeMethod(this, [this, response]() {
          imu_alignment_value_label_->setText("运行时已对齐，但无法读取最终偏置");
          setStatus(
            "IMU 运行时已对齐，但参数读取服务不可用，未写回配置: " +
            QString::fromStdString(response->message));
        }, Qt::QueuedConnection);
        return;
      }

      auto get_request = std::make_shared<rcl_interfaces::srv::GetParameters::Request>();
      get_request->names = {"imu_yaw_offset"};
      get_imu_offset_client_->async_send_request(
        get_request,
        [this, map_yaw, imu_yaw](
          rclcpp::Client<rcl_interfaces::srv::GetParameters>::SharedFuture get_future)
        {
          const auto parameters = get_future.get();
          if (parameters->values.empty()) {
            QMetaObject::invokeMethod(this, [this]() {
              imu_alignment_value_label_->setText("运行时已对齐，但未读取到最终偏置");
              setStatus("IMU 运行时已对齐，但参数值为空，未写回配置");
            }, Qt::QueuedConnection);
            return;
          }
          const auto & value = parameters->values.front();
          if (value.type != rcl_interfaces::msg::ParameterType::PARAMETER_DOUBLE ||
            !std::isfinite(value.double_value))
          {
            QMetaObject::invokeMethod(this, [this]() {
              imu_alignment_value_label_->setText("运行时已对齐，但最终偏置类型无效");
              setStatus("IMU 运行时已对齐，但参数类型无效，未写回配置");
            }, Qt::QueuedConnection);
            return;
          }
          const double applied_offset = value.double_value;
          QMetaObject::invokeMethod(
            this, [this, map_yaw, imu_yaw, applied_offset]() {
              QString save_error;
              if (!saveImuYawOffset(applied_offset, save_error)) {
                imu_alignment_value_label_->setText(
                  QString("运行时已对齐：地图 %1°，IMU %2°，偏置 %3°；未保存")
                  .arg(map_yaw * kRadiansToDegrees, 0, 'f', 2)
                  .arg(imu_yaw * kRadiansToDegrees, 0, 'f', 2)
                  .arg(applied_offset * kRadiansToDegrees, 0, 'f', 2));
                setStatus("IMU 运行时已对齐，但写回配置失败: " + save_error);
                return;
              }

              imu_alignment_value_label_->setText(
                QString("已对齐：地图 %1°，IMU %2°，偏置 %3°")
                .arg(map_yaw * kRadiansToDegrees, 0, 'f', 2)
                .arg(imu_yaw * kRadiansToDegrees, 0, 'f', 2)
                .arg(applied_offset * kRadiansToDegrees, 0, 'f', 2));
              setStatus("IMU 已对齐到地图，并写回恢复参数");
            }, Qt::QueuedConnection);
        }
      );
    });
}

void DiagnosticsWidget::sendWeighRequest(
  const QString & command, const QStringList & args, const bool confirm)
{
  if (!weigh_client_ || !weigh_client_->service_is_ready()) {
    setStatus("称重命令服务不可用");
    return;
  }
  if (confirm &&
    QMessageBox::question(
      this, "确认称重标定", "该命令会修改称重模块状态，确认继续？",
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
  {
    return;
  }
  auto request = std::make_shared<picker_interfaces::srv::SJ101MCommand::Request>();
  request->command = command.toStdString();
  for (const auto & arg : args) request->args.push_back(arg.trimmed().toStdString());
  appendWeighLog("发送: " + command + (args.isEmpty() ? QString() : " " + args.join(",")));
  if (command == "CAL" || command == "CALW" || command == "CAL?") {
    cal_status_label_->setText("校准状态: 已发送");
    appendCalibrationFeedback("发送: " + command);
  }
  setStatus("正在执行称重命令 " + command);
  weigh_client_->async_send_request(
    request,
    [this, command](rclcpp::Client<picker_interfaces::srv::SJ101MCommand>::SharedFuture future) {
    const auto response = future.get();
    QMetaObject::invokeMethod(this, [this, command, response]() {
      appendWeighLog(QString("CMD: %1 %2").arg(command, response->success ? "成功" : "失败"));
      if (!response->response.empty()) appendWeighLog(QString::fromStdString(response->response));
      if (command == "CAL" || command == "CALW" || command == "CAL?") {
        cal_status_label_->setText(QString("校准状态: %1").arg(response->success ? "成功" : "失败"));
        appendCalibrationFeedback(QString("%1: %2").arg(command, response->success ? "成功" : "失败"));
        if (!response->response.empty()) appendCalibrationFeedback("返回: " + QString::fromStdString(response->response));
      }
      setStatus(
        command + (response->success ? " 成功: " : " 失败: ") +
        QString::fromStdString(response->response));
    }, Qt::QueuedConnection);
    });
}

void DiagnosticsWidget::sendWeighCommand()
{
  const QString command = weigh_command_combo_->currentText();
  QStringList args;
  if (command == "CAL") {
    args = weigh_args_edit_->text().split(',', Qt::SkipEmptyParts);
    if (args.size() != 4) {
      QMessageBox::warning(this, "参数错误", "CAL 必须填写 4 个逗号分隔参数");
      return;
    }
  }
  sendWeighRequest(command, args, command == "ZERO" || command == "CAL" || command == "CALW");
}

void DiagnosticsWidget::appendWeighLog(const QString & text)
{
  if (weigh_log_text_) {
    weigh_log_text_->append(QString("[%1] %2")
      .arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"), text));
  }
}

void DiagnosticsWidget::appendCalibrationFeedback(const QString & text)
{
  if (cal_feedback_text_) {
    cal_feedback_text_->append(QString("[%1] %2")
      .arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"), text));
  }
}

QString DiagnosticsWidget::currentValue(const QComboBox * combo) const
{
  return combo ? combo->currentData().toString() : QString();
}

void DiagnosticsWidget::sendArmMove(const int command, const QString & name)
{
  if (stationary_samples_.load() < kRequiredStationarySamples) {
    QMessageBox::warning(this, "动作被阻止", "未确认底盘连续静止，不能执行机械臂维护动作");
    return;
  }
  if (route_active_.load() || arm_move_active_.load() || arm_grab_active_.load()) {
    QMessageBox::warning(this, "动作被阻止", "当前存在导航、抓取或机械臂运动任务");
    return;
  }
  if (QMessageBox::question(
      this, "确认机械臂动作", "即将" + name + "。请确认机械臂周围无人且无障碍物。",
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
  {
    return;
  }
  const auto arms = picker_diagnostics::armStatuses(diagnostics_cache_.snapshot());
  if (picker_diagnostics::worstLevel(arms) != picker_diagnostics::Status::OK) {
    QMessageBox::warning(this, "动作被阻止", "机械臂诊断异常、缺失或超时，请检查 /diagnostics");
    return;
  }
  dispatchArmMove(command, name);
}

void DiagnosticsWidget::dispatchArmMove(const int command, const QString & name)
{
  if (!arm_move_client_ || !arm_move_client_->wait_for_action_server(std::chrono::seconds(1))) {
    QMetaObject::invokeMethod(this, [this]() { setStatus("机械臂运动 Action 不可用"); }, Qt::QueuedConnection);
    return;
  }
  PickerArmMove::Goal goal;
  goal.cmd = command;
  auto options = rclcpp_action::Client<PickerArmMove>::SendGoalOptions();
  options.goal_response_callback = [this, name](const ArmGoalHandle::SharedPtr handle) {
      QMetaObject::invokeMethod(this, [this, name, handle]() {
        setStatus(handle ? name + " 已接受" : name + " 被拒绝");
      }, Qt::QueuedConnection);
    };
  options.feedback_callback = [this](
    ArmGoalHandle::SharedPtr,
    const std::shared_ptr<const PickerArmMove::Feedback> feedback)
    {
      QMetaObject::invokeMethod(this, [this, feedback]() {
        arm_state_label_->setText(
          QString("机械臂状态: %1，进度 %2%")
          .arg(QString::fromStdString(feedback->status)).arg(feedback->progress));
      }, Qt::QueuedConnection);
    };
  options.result_callback = [this, name](const ArmGoalHandle::WrappedResult & result) {
      QMetaObject::invokeMethod(this, [this, name, result]() {
        const bool success = result.code == rclcpp_action::ResultCode::SUCCEEDED &&
          result.result && result.result->success;
        setStatus(name + (success ? " 完成" : " 失败或已取消"));
      }, Qt::QueuedConnection);
    };
  arm_move_client_->async_send_goal(goal, options);
}

}  // namespace picker_studio
