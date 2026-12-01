#include "picker_studio/ui/safety_gateway_widget.hpp"

#include <set>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include "picker_studio/service/project_paths.hpp"

namespace picker_studio
{

SafetyGatewayWidget::SafetyGatewayWidget(
  QWidget * parent, std::shared_ptr<RosAdapter> ros_adapter)
: QWidget(parent), ros_adapter_(std::move(ros_adapter))
{
  if (!ros_adapter_) {
    ros_adapter_ = std::make_shared<RosAdapter>();
  }
  auto * layout = new QVBoxLayout(this);
  auto * form = new QFormLayout();
  gateway_status_ = new QLabel("等待 ROS 图信息", this);
  monitors_status_ = new QLabel("等待 ROS 图信息", this);
  form->addRow("状态上报节点", gateway_status_);
  form->addRow("安全监测节点", monitors_status_);
  layout->addLayout(form);

  auto * params_group = new QGroupBox("状态上报参数", this);
  auto * params_layout = new QVBoxLayout(params_group);
  params_file_label_ = new QLabel(params_group);
  params_file_label_->setWordWrap(true);
  params_layout->addWidget(params_file_label_);
  auto * scroll = new QScrollArea(params_group);
  scroll->setWidgetResizable(true);
  auto * params_widget = new QWidget(scroll);
  params_form_ = new QFormLayout(params_widget);
  scroll->setWidget(params_widget);
  params_layout->addWidget(scroll, 1);
  params_status_label_ = new QLabel(params_group);
  params_layout->addWidget(params_status_label_);
  auto * buttons = new QHBoxLayout();
  auto * reload_button = new QPushButton("刷新参数", params_group);
  auto * save_button = new QPushButton("保存参数", params_group);
  buttons->addWidget(reload_button);
  buttons->addWidget(save_button);
  buttons->addStretch(1);
  params_layout->addLayout(buttons);
  layout->addWidget(params_group, 1);
  layout->addStretch(1);
  connect(reload_button, &QPushButton::clicked, this, [this]() { loadParameters(); });
  connect(save_button, &QPushButton::clicked, this, [this]() { saveParameters(); });
  loadParameters();

  if (ros_adapter_->available()) {
    graph_node_ = ros_adapter_->node();
  }
  refresh_timer_ = new QTimer(this);
  refresh_timer_->setInterval(1500);
  connect(refresh_timer_, &QTimer::timeout, this, [this]() { refreshStatus(); });
  refresh_timer_->start();
  refreshStatus();
}

SafetyGatewayWidget::~SafetyGatewayWidget()
{
  if (refresh_timer_) refresh_timer_->stop();
}

void SafetyGatewayWidget::refreshStatus()
{
  if (!graph_node_ || !ros_adapter_->available()) {
    gateway_status_->setText("ROS 不可用");
    monitors_status_->setText("ROS 不可用");
    return;
  }
  std::set<std::string> names;
  try {
    const auto node_names = graph_node_->get_node_names();
    names.insert(node_names.begin(), node_names.end());
  } catch (const std::exception &) {
    gateway_status_->setText("无法读取 ROS 节点");
    monitors_status_->setText("无法读取 ROS 节点");
    return;
  }
  const auto node_up = [&names](const std::string & name) {
      return names.count(name) > 0U || names.count("/" + name) > 0U;
    };
  gateway_status_->setText(node_up("picker_status_gateway") ? "在线" : "离线");
  const bool node_monitor = node_up("picker_diagnostics");
  const bool arm_monitor = node_up("diagnostic_aggregator");
  monitors_status_->setText(
    QString("系统诊断 %1，聚合器 %2")
    .arg(node_monitor ? "在线" : "离线", arm_monitor ? "在线" : "离线"));
}

void SafetyGatewayWidget::loadParameters()
{
  std::string error;
  auto all_settings = settings_repository_.scan(error);
  if (!error.empty()) {
    params_status_label_->setText(QString::fromStdString(error));
    return;
  }

  settings_.clear();
  for (auto & setting : all_settings) {
    if (setting.runtime_node == "/picker_status_gateway") {
      settings_.push_back(std::move(setting));
    }
  }
  while (params_form_->rowCount() > 0) {
    params_form_->removeRow(0);
  }
  editors_.clear();
  for (const auto & setting : settings_) {
    QWidget * editor = nullptr;
    if (setting.value_type == SettingValueType::Enum && !setting.enum_values.empty()) {
      auto * combo = new QComboBox(this);
      for (const auto & value : setting.enum_values) {
        combo->addItem(QString::fromStdString(value));
      }
      combo->setCurrentText(QString::fromStdString(setting.value));
      editor = combo;
    } else {
      auto * line = new QLineEdit(QString::fromStdString(setting.value), this);
      if (setting.value_type == SettingValueType::Secret) {
        line->setEchoMode(QLineEdit::Password);
      }
      editor = line;
    }
    editors_[setting.id] = editor;
    params_form_->addRow(QString::fromStdString(setting.label), editor);
  }
  params_file_label_->setText(
    "配置文件：" + QString::fromStdString(
      (ProjectPaths::configRoot() / "picker_studio/picker_safety_params.yaml").string()));
  params_status_label_->setText(settings_.empty() ? "未找到状态上报参数" : "保存后需重启状态上报节点生效");
}

void SafetyGatewayWidget::saveParameters()
{
  for (auto & setting : settings_) {
    const auto found = editors_.find(setting.id);
    if (found == editors_.end()) {
      continue;
    }
    if (auto * combo = qobject_cast<QComboBox *>(found->second)) {
      setting.value = combo->currentText().toStdString();
    } else if (auto * line = qobject_cast<QLineEdit *>(found->second)) {
      setting.value = line->text().toStdString();
    }
  }

  std::string error;
  if (!settings_repository_.save(settings_, error)) {
    params_status_label_->setText(QString::fromStdString(error));
    return;
  }
  params_status_label_->setText(
    "已保存；备份：" + QString::fromStdString(settings_repository_.lastBackupPath()) +
    "。重启状态上报节点后生效。");
  loadParameters();
}

}  // namespace picker_studio
