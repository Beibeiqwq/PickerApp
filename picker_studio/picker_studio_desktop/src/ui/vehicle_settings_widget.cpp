#include "picker_studio/ui/vehicle_settings_widget.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <map>
#include <set>

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDoubleValidator>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolButton>
#include <QVBoxLayout>

#include <rcl_interfaces/msg/parameter.hpp>
#include <rcl_interfaces/msg/parameter_type.hpp>
#include <rcl_interfaces/srv/get_parameters.hpp>
#include <rcl_interfaces/srv/set_parameters.hpp>

namespace picker_studio
{

namespace
{

QString lowerQString(const std::string & text)
{
  return QString::fromStdString(text).toLower();
}

std::string lowerText(std::string text)
{
  std::transform(text.begin(), text.end(), text.begin(), [](const unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return text;
}

}  // namespace

VehicleSettingsWidget::VehicleSettingsWidget(
  QWidget * parent, std::shared_ptr<RosAdapter> ros_adapter)
: QWidget(parent),
  repository_(SettingsRepository::defaultWorkspaceRoot()),
  ros_adapter_(std::move(ros_adapter))
{
  if (!ros_adapter_) {
    ros_adapter_ = std::make_shared<RosAdapter>();
  }
  node_ = ros_adapter_->node();
  buildUi();
  refreshSettings();
}

void VehicleSettingsWidget::buildUi()
{
  auto * layout = new QVBoxLayout(this);
  layout->setContentsMargins(20, 16, 20, 16);
  layout->setSpacing(12);
  auto * heading = new QLabel("常用参数", this);
  heading->setObjectName("pageTitle");
  layout->addWidget(heading);
  auto * toolbar = new QHBoxLayout();

  search_edit_ = new QLineEdit(this);
  search_edit_->setPlaceholderText("搜索参数、字段或文件");
  search_edit_->setClearButtonEnabled(true);
  group_combo_ = new QComboBox(this);
  group_combo_->setMinimumWidth(140);
  node_combo_ = new QComboBox(this);
  node_combo_->setMinimumWidth(190);
  show_advanced_checkbox_ = new QCheckBox("显示高级参数", this);

  auto * refresh_button = new QPushButton("刷新", this);
  auto * diff_button = new QPushButton("查看修改", this);
  apply_button_ = new QPushButton("应用实时参数", this);
  save_button_ = new QPushButton("保存全部", this);
  restore_button_ = new QPushButton("恢复上次保存", this);

  toolbar->addWidget(group_combo_);
  toolbar->addWidget(node_combo_);
  toolbar->addWidget(show_advanced_checkbox_);
  toolbar->addWidget(search_edit_, 1);
  toolbar->addWidget(refresh_button);
  toolbar->addWidget(diff_button);
  toolbar->addWidget(apply_button_);
  toolbar->addWidget(save_button_);
  toolbar->addWidget(restore_button_);
  layout->addLayout(toolbar);

  status_label_ = new QLabel(this);
  status_label_->setWordWrap(true);
  layout->addWidget(status_label_);

  table_ = new QTableWidget(this);
  table_->setColumnCount(7);
  table_->setHorizontalHeaderLabels(
    {"分类", "设置", "值", "单位", "状态 / 生效方式", "来源", "配置范围"});
  table_->verticalHeader()->setVisible(false);
  table_->setAlternatingRowColors(true);
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
  table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
  table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
  table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);
  layout->addWidget(table_, 1);

  connect(refresh_button, &QPushButton::clicked, this, [this]() { refreshSettings(); });
  connect(diff_button, &QPushButton::clicked, this, [this]() { showChanges(); });
  connect(apply_button_, &QPushButton::clicked, this, [this]() { applyLiveChanges(); });
  connect(save_button_, &QPushButton::clicked, this, [this]() { saveChanges(); });
  connect(restore_button_, &QPushButton::clicked, this, [this]() { restoreLastBackup(); });
  connect(search_edit_, &QLineEdit::textChanged, this, [this]() { rebuildTable(); });
  connect(group_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
    this, [this]() { rebuildTable(); });
  connect(node_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
    this, [this]() { rebuildTable(); });
  connect(show_advanced_checkbox_, &QCheckBox::toggled, this, [this]() {
    refreshGroupFilter();
    rebuildTable();
  });
}

void VehicleSettingsWidget::refreshSettings()
{
  std::string error;
  auto loaded = repository_.scan(error);
  if (!error.empty()) {
    QMessageBox::warning(this, "加载设置失败", QString::fromStdString(error));
    return;
  }
  settings_ = std::move(loaded);

  refreshGroupFilter();
  const QString previous_node = node_combo_->currentText();
  std::set<std::string> nodes;
  for (const auto & setting : settings_) {
    if (!setting.advanced || show_advanced_checkbox_->isChecked()) {
      nodes.insert(setting.runtime_node.empty() ? "未关联运行节点" : setting.runtime_node);
    }
  }
  node_combo_->blockSignals(true);
  node_combo_->clear();
  node_combo_->addItem("全部节点");
  for (const auto & node : nodes) node_combo_->addItem(QString::fromStdString(node));
  const int previous_node_index = node_combo_->findText(previous_node);
  node_combo_->setCurrentIndex(previous_node_index >= 0 ? previous_node_index : 0);
  node_combo_->blockSignals(false);
  rebuildTable();
  updateStatus();
}

void VehicleSettingsWidget::selectRuntimeNode(const QString & node_name)
{
  const int index = node_combo_->findText(node_name);
  if (index >= 0) node_combo_->setCurrentIndex(index);
}

void VehicleSettingsWidget::refreshGroupFilter()
{
  const QString previous_group = group_combo_->currentText();
  std::set<std::string> groups;
  for (const auto & setting : settings_) {
    if (!setting.advanced || show_advanced_checkbox_->isChecked()) {
      groups.insert(setting.group);
    }
  }
  group_combo_->blockSignals(true);
  group_combo_->clear();
  group_combo_->addItem("全部分类");
  for (const auto & group : groups) {
    group_combo_->addItem(QString::fromStdString(group));
  }
  const int previous_index = group_combo_->findText(previous_group);
  group_combo_->setCurrentIndex(previous_index >= 0 ? previous_index : 0);
  group_combo_->blockSignals(false);
}

bool VehicleSettingsWidget::settingMatchesFilter(const SettingDefinition & setting) const
{
  if (setting.advanced && !show_advanced_checkbox_->isChecked()) {
    return false;
  }
  if (group_combo_->currentIndex() > 0 &&
    group_combo_->currentText() != QString::fromStdString(setting.group))
  {
    return false;
  }
  const QString node = setting.runtime_node.empty() ? "未关联运行节点" :
    QString::fromStdString(setting.runtime_node);
  if (node_combo_->currentIndex() > 0 && node_combo_->currentText() != node) {
    return false;
  }
  const QString query = search_edit_->text().trimmed().toLower();
  if (query.isEmpty()) {
    return true;
  }
  return lowerQString(setting.label).contains(query) ||
         lowerQString(setting.key).contains(query) ||
         lowerQString(setting.key_path).contains(query) ||
         lowerQString(setting.relative_path).contains(query);
}

void VehicleSettingsWidget::rebuildTable()
{
  table_->setRowCount(0);
  for (std::size_t index = 0; index < settings_.size(); ++index) {
    const auto & setting = settings_[index];
    if (!settingMatchesFilter(setting)) {
      continue;
    }
    const int row = table_->rowCount();
    table_->insertRow(row);
    std::vector<QTableWidgetItem *> row_items;
    auto set_item = [this, row, &row_items](const int column, const std::string & value) {
        auto * item = new QTableWidgetItem(QString::fromStdString(value));
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
        table_->setItem(row, column, item);
        row_items.push_back(item);
        return item;
      };
    set_item(0, setting.group);
    auto * setting_item = set_item(1, setting.label);
    setting_item->setToolTip(QString::fromStdString(setting.key_path));
    table_->setCellWidget(row, 2, createValueEditor(index));
    set_item(3, setting.unit);
    set_item(4, setting.commented_out ? "已注释（不生效）" : settingApplyModeName(setting.apply_mode));
    auto * source_item = set_item(5, setting.relative_path);
    source_item->setToolTip(QString::fromStdString(setting.key_path));
    set_item(6, setting.advanced ? "高级" : "常用");
    if (setting.commented_out) {
      const QColor warning_background("#fff3cd");
      const QColor warning_text("#8a4b00");
      for (auto * item : row_items) {
        item->setBackground(warning_background);
        item->setForeground(warning_text);
        item->setToolTip("该参数整行被 # 注释，当前不会生效");
      }
    }
  }
}

QWidget * VehicleSettingsWidget::createValueEditor(const std::size_t setting_index)
{
  auto & setting = settings_.at(setting_index);
  if (setting.value_type == SettingValueType::Boolean) {
    auto * check = new QCheckBox(this);
    check->setChecked(QString::fromStdString(setting.value).compare("true", Qt::CaseInsensitive) == 0);
    check->setEnabled(!setting.commented_out);
    check->setToolTip(QString::fromStdString(setting.key_path));
    connect(check, &QCheckBox::toggled, this, [this, setting_index](const bool checked) {
      settings_.at(setting_index).value = checked ? "true" : "false";
      updateStatus();
    });
    auto * container = new QWidget(this);
    auto * row = new QHBoxLayout(container);
    row->setContentsMargins(4, 0, 4, 0);
    row->addWidget(check);
    row->addStretch(1);
    return container;
  }
  if (setting.value_type == SettingValueType::Enum) {
    auto * combo = new QComboBox(this);
    for (const auto & option : setting.enum_values) {
      combo->addItem(QString::fromStdString(option));
    }
    combo->setCurrentText(QString::fromStdString(setting.value));
    combo->setEnabled(!setting.commented_out);
    connect(combo, &QComboBox::currentTextChanged, this, [this, setting_index](const QString & value) {
      settings_.at(setting_index).value = value.toStdString();
      updateStatus();
    });
    return combo;
  }

  if ((setting.value_type == SettingValueType::Integer ||
    setting.value_type == SettingValueType::Double) && setting.minimum && setting.maximum)
  {
    if (setting.value_type == SettingValueType::Integer) {
      auto * spin = new QSpinBox(this);
      spin->setRange(static_cast<int>(*setting.minimum), static_cast<int>(*setting.maximum));
      spin->setValue(std::stoi(setting.value));
      spin->setEnabled(!setting.commented_out);
      connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this,
        [this, setting_index](const int value) {
          settings_.at(setting_index).value = std::to_string(value);
          updateStatus();
        });
      return spin;
    }
    auto * spin = new QDoubleSpinBox(this);
    spin->setRange(*setting.minimum, *setting.maximum);
    spin->setDecimals(6);
    spin->setSingleStep(std::max(0.001, (*setting.maximum - *setting.minimum) / 100.0));
    spin->setValue(std::stod(setting.value));
    spin->setEnabled(!setting.commented_out);
    connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
      [this, setting_index](const double value) {
        settings_.at(setting_index).value = QString::number(value, 'g', 12).toStdString();
        updateStatus();
      });
    return spin;
  }

  auto * editor = new QLineEdit(QString::fromStdString(setting.value), this);
  editor->setEnabled(!setting.commented_out);
  if (setting.value_type == SettingValueType::Integer) {
    editor->setValidator(new QIntValidator(editor));
  } else if (setting.value_type == SettingValueType::Double) {
    auto * validator = new QDoubleValidator(editor);
    validator->setNotation(QDoubleValidator::StandardNotation);
    editor->setValidator(validator);
  }
  connect(editor, &QLineEdit::textChanged, this, [this, setting_index](const QString & value) {
    settings_.at(setting_index).value = value.toStdString();
    updateStatus();
  });

  const bool is_secret = setting.value_type == SettingValueType::Secret;
  const bool can_browse = setting.value_type == SettingValueType::Path &&
    (setting.key.find("file") != std::string::npos ||
    setting.key.find("_dir") != std::string::npos ||
    setting.key.find("path") != std::string::npos);
  if (!is_secret && !can_browse) {
    return editor;
  }

  auto * container = new QWidget(this);
  auto * row = new QHBoxLayout(container);
  row->setContentsMargins(0, 0, 0, 0);
  row->addWidget(editor, 1);
  auto * tool = new QToolButton(container);
  tool->setText("...");
  if (is_secret) {
    editor->setEchoMode(QLineEdit::Password);
    tool->setToolTip("显示或隐藏敏感值");
    connect(tool, &QToolButton::clicked, this, [editor]() {
      editor->setEchoMode(
        editor->echoMode() == QLineEdit::Password ? QLineEdit::Normal : QLineEdit::Password);
    });
  } else {
    tool->setToolTip("选择路径");
    connect(tool, &QToolButton::clicked, this, [this, editor, setting_index]() {
      const auto & current = settings_.at(setting_index);
      QString path;
      if (current.key.find("_dir") != std::string::npos) {
        path = QFileDialog::getExistingDirectory(this, "选择目录", editor->text());
      } else {
        path = QFileDialog::getOpenFileName(this, "选择文件", editor->text());
      }
      if (!path.isEmpty()) {
        editor->setText(path);
      }
    });
  }
  row->addWidget(tool);
  return container;
}

void VehicleSettingsWidget::updateStatus()
{
  const auto dirty = std::count_if(settings_.begin(), settings_.end(), [](const auto & setting) {
    return setting.dirty();
  });
  const auto live = std::count_if(settings_.begin(), settings_.end(), [](const auto & setting) {
    return setting.dirty() && setting.apply_mode == SettingApplyMode::Live;
  });
  const auto common = std::count_if(settings_.begin(), settings_.end(), [](const auto & setting) {
    return !setting.advanced;
  });
  const auto commented = std::count_if(settings_.begin(), settings_.end(), [](const auto & setting) {
    return setting.commented_out;
  });
  status_label_->setText(
    QString("常用 %1 项 / 全部 %2 项，已注释 %3 项；待保存 %4 项，其中 %5 项可实时应用")
    .arg(common).arg(settings_.size()).arg(commented).arg(dirty).arg(live));
  save_button_->setEnabled(dirty > 0);
  apply_button_->setEnabled(live > 0 && node_ != nullptr);
  restore_button_->setEnabled(!repository_.lastBackupPath().empty());
}

void VehicleSettingsWidget::showChanges()
{
  QMessageBox box(this);
  box.setWindowTitle("待保存修改");
  box.setText("整车设置修改明细");
  box.setDetailedText(QString::fromStdString(repository_.diffSummary(settings_)));
  box.exec();
}

void VehicleSettingsWidget::saveChanges()
{
  const auto count = std::count_if(settings_.begin(), settings_.end(), [](const auto & setting) {
    return setting.dirty();
  });
  if (count == 0) {
    return;
  }
  QMessageBox confirm(this);
  confirm.setWindowTitle("确认保存整车设置");
  confirm.setText(QString("将保存 %1 项修改，原文件会自动备份。").arg(count));
  confirm.setDetailedText(QString::fromStdString(repository_.diffSummary(settings_)));
  confirm.setStandardButtons(QMessageBox::Save | QMessageBox::Cancel);
  confirm.setDefaultButton(QMessageBox::Cancel);
  if (confirm.exec() != QMessageBox::Save) {
    return;
  }

  std::set<std::string> restart_nodes;
  bool restart_stack = false;
  for (const auto & setting : settings_) {
    if (!setting.dirty()) continue;
    if (setting.apply_mode == SettingApplyMode::RestartStack) restart_stack = true;
    if (setting.apply_mode == SettingApplyMode::RestartNode) {
      restart_nodes.insert(setting.runtime_node.empty() ? setting.group : setting.runtime_node);
    }
  }
  std::string error;
  if (!repository_.save(settings_, error)) {
    QMessageBox::warning(this, "保存失败", QString::fromStdString(error));
    return;
  }
  updateStatus();
  QString impact;
  if (restart_stack) impact += "\n\n部分设置需要在启动中心手动重启整车后生效。";
  if (!restart_nodes.empty()) {
    QStringList nodes;
    for (const auto & node : restart_nodes) nodes << QString::fromStdString(node);
    impact += "\n\n需要手动重启的节点/模块：" + nodes.join("、");
  }
  QMessageBox::information(this, "保存完成",
    "配置已保存，备份位置:\n" + QString::fromStdString(repository_.lastBackupPath()) + impact);
}

bool VehicleSettingsWidget::verifyRuntimeValue(
  const SettingDefinition & setting,
  const rcl_interfaces::msg::ParameterValue & value) const
{
  using ParameterType = rcl_interfaces::msg::ParameterType;
  if (setting.value_type == SettingValueType::Boolean) {
    return value.type == ParameterType::PARAMETER_BOOL &&
           value.bool_value == (QString::fromStdString(setting.value).compare("true", Qt::CaseInsensitive) == 0);
  }
  if (setting.value_type == SettingValueType::Integer) {
    return value.type == ParameterType::PARAMETER_INTEGER &&
           value.integer_value == std::stoll(setting.value);
  }
  if (setting.value_type == SettingValueType::Double) {
    return value.type == ParameterType::PARAMETER_DOUBLE &&
           std::abs(value.double_value - std::stod(setting.value)) < 1e-9;
  }
  return value.type == ParameterType::PARAMETER_STRING && value.string_value == setting.value;
}

void VehicleSettingsWidget::applyLiveChanges()
{
  if (!node_ || !ros_adapter_->available()) {
    QMessageBox::warning(this, "应用失败", "ROS 当前不可用");
    return;
  }
  std::map<std::string, std::vector<SettingDefinition *>> by_node;
  for (auto & setting : settings_) {
    if (setting.dirty() && setting.apply_mode == SettingApplyMode::Live) {
      std::string error;
      if (!repository_.validate(setting, setting.value, error)) {
        QMessageBox::warning(this, "参数校验失败", QString::fromStdString(error));
        return;
      }
      by_node[setting.runtime_node].push_back(&setting);
    }
  }
  if (by_node.empty()) {
    return;
  }

  using ParameterType = rcl_interfaces::msg::ParameterType;
  for (const auto & [node_name, settings] : by_node) {
    auto set_client = node_->create_client<rcl_interfaces::srv::SetParameters>(
      node_name + "/set_parameters");
    if (!set_client->wait_for_service(std::chrono::seconds(1))) {
      QMessageBox::warning(this, "应用失败", QString::fromStdString(node_name + " 参数服务不可用"));
      return;
    }
    auto request = std::make_shared<rcl_interfaces::srv::SetParameters::Request>();
    for (const auto * setting : settings) {
      rcl_interfaces::msg::Parameter parameter;
      parameter.name = setting->runtime_parameter;
      if (setting->value_type == SettingValueType::Boolean) {
        parameter.value.type = ParameterType::PARAMETER_BOOL;
        parameter.value.bool_value = lowerText(setting->value) == "true";
      } else if (setting->value_type == SettingValueType::Integer) {
        parameter.value.type = ParameterType::PARAMETER_INTEGER;
        parameter.value.integer_value = std::stoll(setting->value);
      } else if (setting->value_type == SettingValueType::Double) {
        parameter.value.type = ParameterType::PARAMETER_DOUBLE;
        parameter.value.double_value = std::stod(setting->value);
      } else {
        parameter.value.type = ParameterType::PARAMETER_STRING;
        parameter.value.string_value = setting->value;
      }
      request->parameters.push_back(std::move(parameter));
    }
    auto future = set_client->async_send_request(request);
    if (!ros_adapter_->waitForFuture(future, std::chrono::seconds(2))) {
      QMessageBox::warning(this, "应用失败", QString::fromStdString(node_name + " 参数设置超时"));
      return;
    }
    const auto response = future.get();
    for (const auto & result : response->results) {
      if (!result.successful) {
        QMessageBox::warning(this, "应用失败", QString::fromStdString(result.reason));
        return;
      }
    }

    auto get_client = node_->create_client<rcl_interfaces::srv::GetParameters>(
      node_name + "/get_parameters");
    if (!get_client->wait_for_service(std::chrono::seconds(1))) {
      QMessageBox::warning(this, "回读失败", QString::fromStdString(node_name + " 参数读取服务不可用"));
      return;
    }
    auto get_request = std::make_shared<rcl_interfaces::srv::GetParameters::Request>();
    for (const auto * setting : settings) {
      get_request->names.push_back(setting->runtime_parameter);
    }
    auto get_future = get_client->async_send_request(get_request);
    if (!ros_adapter_->waitForFuture(get_future, std::chrono::seconds(2))) {
      QMessageBox::warning(this, "回读失败", QString::fromStdString(node_name + " 参数读取超时"));
      return;
    }
    const auto get_response = get_future.get();
    if (get_response->values.size() != settings.size()) {
      QMessageBox::warning(this, "回读失败", "参数返回数量不一致");
      return;
    }
    for (std::size_t i = 0; i < settings.size(); ++i) {
      if (!verifyRuntimeValue(*settings[i], get_response->values[i])) {
        QMessageBox::warning(
          this, "回读失败",
          QString::fromStdString(settings[i]->runtime_parameter + " 的运行值与设置值不一致"));
        return;
      }
    }
  }
  QMessageBox::information(this, "应用完成", "实时参数已应用并完成回读确认；仍需保存文件以便重启后继续生效。");
}

void VehicleSettingsWidget::restoreLastBackup()
{
  if (QMessageBox::question(
      this, "恢复配置", "确认用上次保存前的备份覆盖当前配置吗？",
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
  {
    return;
  }
  std::string error;
  if (!repository_.restoreLastBackup(error)) {
    QMessageBox::warning(this, "恢复失败", QString::fromStdString(error));
    return;
  }
  refreshSettings();
  QMessageBox::information(this, "恢复完成", "已恢复上次保存前的配置");
}

}  // namespace picker_studio
