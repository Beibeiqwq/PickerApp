#include <chrono>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <QComboBox>
#include <QDoubleValidator>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMap>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextStream>
#include <QVBoxLayout>
#include <QWidget>

#include "rcl_interfaces/msg/parameter.hpp"
#include "rcl_interfaces/msg/parameter_type.hpp"
#include "rclcpp/rclcpp.hpp"

#include "picker_studio/ui/nav_controller_tuner_widget.hpp"
#include "picker_studio/service/project_paths.hpp"

namespace picker_studio
{

namespace
{

const std::vector<NavControllerParamSpec> kParams = {
  {"wheelbase", "轴距"},
  {"rear_axle_offset", "后轴偏移"},
  {"max_steer_angle", "最大前轮转角"},
  {"max_steer_rate", "最大转角变化率"},
  {"forward_speed", "前进速度"},
  {"reverse_speed", "倒车速度"},
  {"terminal_reverse_speed", "末端倒车速度"},
  {"lookahead_dist_forward", "前进预瞄距离"},
  {"lookahead_dist_reverse", "倒车预瞄距离"},
  {"k_y_forward", "前进横向增益"},
  {"k_theta_forward", "前进航向增益"},
  {"k_d_forward", "前进微分增益"},
  {"k_i_forward", "前进积分增益"},
  {"k_y_reverse", "倒车横向增益"},
  {"k_theta_reverse", "倒车航向增益"},
  {"k_d_reverse", "倒车微分增益"},
  {"k_i_reverse", "倒车积分增益"},
  {"integral_limit", "积分限幅"},
  {"terminal_dist", "末端收敛距离"},
  {"terminal_yaw_gain", "末端航向增益"},
  {"xy_goal_tolerance", "位置容差"},
  {"yaw_goal_tolerance", "航向容差"},
  {"transform_tolerance", "TF 等待时间"},
  {"prune_distance", "路径裁剪距离"},
  {"off_path_stop_enabled", "脱离路径停车", true},
  {"max_path_deviation", "最大路径偏差"},
  {"off_path_confirm_duration_sec", "脱轨确认时间"},
  {"debug_topics", "发布调试话题", true},
  {"collision_stop_enabled", "启用碰撞停车", true},
  {"collision_check_distance_forward", "前进碰撞检查距离"},
  {"collision_check_distance_reverse", "倒车碰撞检查距离"},
  {"collision_check_step", "碰撞检查步长"},
  {"collision_stop_on_unknown", "未知区域停车", true},
  {"collision_stop_reset_costmap_enabled", "碰撞后清理代价地图", true},
  {"collision_stop_reset_after", "碰撞复位等待"},
  {"collision_stop_reset_cooldown", "碰撞复位冷却"},
  {"collision_stop_reset_wait", "代价地图清理等待"},
};

}  // namespace

NavControllerTunerWidget::NavControllerTunerWidget(
  QWidget * parent, std::shared_ptr<RosAdapter> ros_adapter)
: QWidget(parent), ros_adapter_(std::move(ros_adapter))
{
  if (!ros_adapter_) {
    ros_adapter_ = std::make_shared<RosAdapter>();
  }
  node_ = ros_adapter_->node();
  if (!node_) {
    buildUi();
    status_label_->setText("ROS 未运行");
    return;
  }
  node_->declare_parameter<std::string>("controller_server", "/controller_server");
  node_->declare_parameter<std::string>(
    "nav2_params_file", ProjectPaths::nav2ParamsFile().string());
  initial_server_node_ =
    QString::fromStdString(node_->get_parameter("controller_server").as_string());
  initial_nav2_params_file_ =
    QString::fromStdString(node_->get_parameter("nav2_params_file").as_string());
  buildUi();
  rebuildClients();
}

void NavControllerTunerWidget::buildUi()
  {
    setWindowTitle("导航控制器动态调参");
    resize(760, 720);

    auto * main_layout = new QVBoxLayout(this);
    auto * toolbar = new QHBoxLayout();

    toolbar->addWidget(new QLabel("节点:", this));
    server_node_editor_ = new QLineEdit(this);
    server_node_editor_->setText(normalizeNodeName(initial_server_node_));
    server_node_editor_->setMinimumWidth(220);
    toolbar->addWidget(server_node_editor_);

    auto * detect_button = new QPushButton("探测", this);
    toolbar->addWidget(detect_button);

    toolbar->addWidget(new QLabel("控制器实例:", this));
    controller_combo_ = new QComboBox(this);
    controller_combo_->addItem("FollowPath");
    controller_combo_->addItem("FinalAlignmentFollowPath");
    toolbar->addWidget(controller_combo_);

    auto * read_button = new QPushButton("读取", this);
    auto * apply_button = new QPushButton("应用", this);
    toolbar->addWidget(read_button);
    toolbar->addWidget(apply_button);

    status_label_ = new QLabel("未读取", this);
    toolbar->addWidget(status_label_, 1);
    main_layout->addLayout(toolbar);

    auto * file_toolbar = new QHBoxLayout();
    file_toolbar->addWidget(new QLabel("参数文件:", this));
    params_file_editor_ = new QLineEdit(this);
    params_file_editor_->setText(initial_nav2_params_file_.trimmed().isEmpty() ?
      QString::fromStdString(ProjectPaths::nav2ParamsFile().string()) :
      initial_nav2_params_file_.trimmed());
    file_toolbar->addWidget(params_file_editor_, 1);
    auto * save_yaml_button = new QPushButton("保存到YAML", this);
    file_toolbar->addWidget(save_yaml_button);
    main_layout->addLayout(file_toolbar);

    table_ = new QTableWidget(this);
    table_->setColumnCount(3);
    table_->setHorizontalHeaderLabels(QStringList() << "参数" << "说明" << "值");
    table_->setRowCount(static_cast<int>(kParams.size()));
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);

    auto * validator = new QDoubleValidator(table_);
    validator->setNotation(QDoubleValidator::StandardNotation);
    for (int row = 0; row < table_->rowCount(); ++row) {
      const auto & param = kParams.at(static_cast<std::size_t>(row));
      auto * name_item = new QTableWidgetItem(param.name);
      name_item->setFlags(name_item->flags() & ~Qt::ItemIsEditable);
      auto * label_item = new QTableWidgetItem(param.label);
      label_item->setFlags(label_item->flags() & ~Qt::ItemIsEditable);
      table_->setItem(row, 0, name_item);
      table_->setItem(row, 1, label_item);
      if (param.boolean) {
        auto * value_editor = new QComboBox(table_);
        value_editor->addItems({"false", "true"});
        table_->setCellWidget(row, 2, value_editor);
      } else {
        auto * value_editor = new QLineEdit(table_);
        value_editor->setValidator(validator);
        table_->setCellWidget(row, 2, value_editor);
      }
    }
    table_->resizeColumnsToContents();
    main_layout->addWidget(table_);

    connect(read_button, &QPushButton::clicked, this, [this]() { readParams(); });
    connect(apply_button, &QPushButton::clicked, this, [this]() { applyParams(); });
    connect(save_yaml_button, &QPushButton::clicked, this, [this]() { saveCurrentParamsToYaml(); });
    connect(detect_button, &QPushButton::clicked, this, [this]() { detectServerNode(); });
    connect(server_node_editor_, &QLineEdit::editingFinished, this, [this]() { rebuildClients(); });
    connect(
      controller_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
      this, [this]() { readParams(); });
  }

QString NavControllerTunerWidget::normalizeNodeName(QString node_name) const
  {
    node_name = node_name.trimmed();
    if (node_name.isEmpty()) {
      node_name = "/controller_server";
    }
    if (!node_name.startsWith('/')) {
      node_name.prepend('/');
    }
    while (node_name.size() > 1 && node_name.endsWith('/')) {
      node_name.chop(1);
    }
    return node_name;
  }

QString NavControllerTunerWidget::serverNodeName() const
  {
    return normalizeNodeName(server_node_editor_->text());
  }

QString NavControllerTunerWidget::serviceName(const char * service) const
  {
    return serverNodeName() + "/" + service;
  }

QString NavControllerTunerWidget::controllerId() const
  {
    return controller_combo_->currentText();
  }

std::string NavControllerTunerWidget::fullParamName(const NavControllerParamSpec & param) const
  {
    return controllerId().toStdString() + "." + param.name;
  }

QString NavControllerTunerWidget::valueText(const int row) const
  {
    if (const auto * editor = qobject_cast<QLineEdit *>(table_->cellWidget(row, 2))) {
      return editor->text().trimmed();
    }
    if (const auto * combo = qobject_cast<QComboBox *>(table_->cellWidget(row, 2))) {
      return combo->currentText();
    }
    return {};
  }

void NavControllerTunerWidget::setValueText(const int row, const QString & value)
  {
    if (auto * editor = qobject_cast<QLineEdit *>(table_->cellWidget(row, 2))) {
      editor->setText(value);
      return;
    }
    if (auto * combo = qobject_cast<QComboBox *>(table_->cellWidget(row, 2))) {
      combo->setCurrentText(value.toLower() == "true" ? "true" : "false");
    }
  }

QString NavControllerTunerWidget::nav2ParamsFile() const
  {
    const auto path = params_file_editor_ ? params_file_editor_->text().trimmed() : QString();
    return path.isEmpty() ?
      QString::fromStdString(ProjectPaths::nav2ParamsFile().string()) : path;
  }

QString NavControllerTunerWidget::formatYamlDouble(double value) const
  {
    QString text = QString::number(value, 'g', 12);
    if (!text.contains('.') && !text.contains('e') && !text.contains('E')) {
      text += ".0";
    }
    return text;
  }

bool NavControllerTunerWidget::collectTableValues(QMap<QString, QString> & values)
  {
    values.clear();
    for (int row = 0; row < table_->rowCount(); ++row) {
      const auto & param = kParams.at(static_cast<std::size_t>(row));
      const QString text = valueText(row);
      if (param.boolean) {
        values.insert(QString::fromUtf8(param.name), text);
        continue;
      }
      bool ok = false;
      const double value = text.toDouble(&ok);
      if (!ok) {
        QMessageBox::information(
          this, "提示",
          QString("参数值不是数字: %1").arg(param.name));
        return false;
      }

      values.insert(
        QString::fromUtf8(param.name),
        formatYamlDouble(value));
    }
    return true;
  }

QString NavControllerTunerWidget::discoverControllerServer()
  {
    const std::string suffix = "/get_parameters";
    QString fallback;

    for (const auto & service : node_->get_service_names_and_types()) {
      const auto & name = service.first;
      if (name.size() <= suffix.size() ||
        name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
      {
        continue;
      }

      const auto node_name = QString::fromStdString(name.substr(0, name.size() - suffix.size()));
      if (node_name == "/controller_server") {
        return node_name;
      }
      if (node_name.contains("controller_server") && fallback.isEmpty()) {
        fallback = node_name;
      }
    }

    return fallback;
  }

void NavControllerTunerWidget::detectServerNode()
  {
    const auto detected = discoverControllerServer();
    if (detected.isEmpty()) {
      status_label_->setText("未发现 controller_server 参数服务");
      return;
    }

    server_node_editor_->setText(detected);
    rebuildClients();
    status_label_->setText("已探测: " + detected);
    readParams();
  }

void NavControllerTunerWidget::rebuildClients()
  {
    const auto node_name = serverNodeName();
    server_node_editor_->setText(node_name);
    if (node_name == current_server_node_ && get_client_ && set_client_) {
      return;
    }

    current_server_node_ = node_name;
    get_client_ = node_->create_client<GetParameters>(
      (node_name + "/get_parameters").toStdString());
    set_client_ = node_->create_client<SetParameters>(
      (node_name + "/set_parameters").toStdString());
  }

bool NavControllerTunerWidget::waitForService(const rclcpp::ClientBase::SharedPtr & client, const QString & name)
  {
    if (client && client->wait_for_service(std::chrono::seconds(2))) {
      return true;
    }

    const auto detected = discoverControllerServer();
    if (!detected.isEmpty() && detected != serverNodeName()) {
      const bool is_get_service = name.endsWith("/get_parameters");
      server_node_editor_->setText(detected);
      rebuildClients();
      const auto retry_client = is_get_service ?
        std::static_pointer_cast<rclcpp::ClientBase>(get_client_) :
        std::static_pointer_cast<rclcpp::ClientBase>(set_client_);
      const auto retry_name = serviceName(is_get_service ? "get_parameters" : "set_parameters");
      if (retry_client && retry_client->wait_for_service(std::chrono::seconds(2))) {
        status_label_->setText("已切换到 " + detected);
        return true;
      }
      status_label_->setText(retry_name + " 不可用");
      return false;
    }

    status_label_->setText(name + " 不可用");
    return false;
  }

void NavControllerTunerWidget::readParams()
  {
    if (!ros_adapter_ || !ros_adapter_->available()) {
      status_label_->setText("ROS 未运行");
      return;
    }
    rebuildClients();
    if (!waitForService(get_client_, serviceName("get_parameters"))) {
      return;
    }

    auto request = std::make_shared<GetParameters::Request>();
    for (const auto & param : kParams) {
      request->names.push_back(fullParamName(param));
    }

    status_label_->setText("读取中...");
    auto future = get_client_->async_send_request(request);
    if (!ros_adapter_->waitForFuture(future, std::chrono::seconds(1))) {
      status_label_->setText("读取超时");
      return;
    }

    const auto response = future.get();
    if (response->values.size() != kParams.size()) {
      status_label_->setText("读取返回数量异常");
      return;
    }

    for (std::size_t i = 0; i < response->values.size() && i < kParams.size(); ++i) {
      const auto & value = response->values.at(i);
      if (value.type == rcl_interfaces::msg::ParameterType::PARAMETER_DOUBLE) {
        setValueText(static_cast<int>(i), QString::number(value.double_value, 'f', 6));
      } else if (value.type == rcl_interfaces::msg::ParameterType::PARAMETER_INTEGER) {
        setValueText(static_cast<int>(i), QString::number(value.integer_value));
      } else if (value.type == rcl_interfaces::msg::ParameterType::PARAMETER_BOOL) {
        setValueText(static_cast<int>(i), value.bool_value ? "true" : "false");
      } else {
        status_label_->setText(
          QString("缺少参数: %1").arg(QString::fromStdString(request->names.at(i))));
        return;
      }
    }

    status_label_->setText("参数已读取");
  }

void NavControllerTunerWidget::applyParams()
  {
    if (!ros_adapter_ || !ros_adapter_->available()) {
      status_label_->setText("ROS 未运行");
      return;
    }
    rebuildClients();
    if (!waitForService(set_client_, serviceName("set_parameters"))) {
      return;
    }

    auto request = std::make_shared<SetParameters::Request>();
    for (int row = 0; row < table_->rowCount(); ++row) {
      const auto & param_spec = kParams.at(static_cast<std::size_t>(row));
      const QString text = valueText(row);
      rcl_interfaces::msg::Parameter parameter;
      parameter.name = fullParamName(param_spec);
      if (param_spec.boolean) {
        parameter.value.type = rcl_interfaces::msg::ParameterType::PARAMETER_BOOL;
        parameter.value.bool_value = text == "true";
        request->parameters.push_back(std::move(parameter));
        continue;
      }
      bool ok = false;
      const double value = text.toDouble(&ok);
      if (!ok) {
        QMessageBox::information(
          this, "提示",
          QString("参数值不是数字: %1").arg(param_spec.name));
        return;
      }

      parameter.value.type = rcl_interfaces::msg::ParameterType::PARAMETER_DOUBLE;
      parameter.value.double_value = value;
      request->parameters.push_back(parameter);
    }

    status_label_->setText("应用中...");
    auto future = set_client_->async_send_request(request);
    if (!ros_adapter_->waitForFuture(future, std::chrono::seconds(1))) {
      status_label_->setText("应用超时");
      return;
    }

    const auto response = future.get();
    if (response->results.size() != request->parameters.size()) {
      status_label_->setText("应用返回数量异常");
      return;
    }
    for (const auto & item : response->results) {
      if (!item.successful) {
        const auto reason = QString::fromStdString(item.reason);
        status_label_->setText(reason.isEmpty() ? "应用失败" : reason);
        return;
      }
    }

    status_label_->setText("参数已应用");
    readParams();
  }

void NavControllerTunerWidget::saveCurrentParamsToYaml()
  {
    QMap<QString, QString> values;
    if (!collectTableValues(values)) {
      return;
    }

    const QString file_path = nav2ParamsFile();
    QFile file(file_path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
      QMessageBox::warning(this, "保存失败", "无法读取参数文件:\n" + file_path);
      return;
    }

    QTextStream reader(&file);
    reader.setCodec("UTF-8");
    const QString content = reader.readAll();
    file.close();

    const bool had_trailing_newline = content.endsWith('\n');
    QStringList lines = content.split('\n');
    if (had_trailing_newline && !lines.isEmpty()) {
      lines.removeLast();
    }

    const QString section_name = controllerId();
    const QRegularExpression section_re(
      QStringLiteral("^(\\s*)%1:\\s*(#.*)?$").arg(QRegularExpression::escape(section_name)));

    int section_start = -1;
    int section_indent = -1;
    for (int i = 0; i < lines.size(); ++i) {
      const auto match = section_re.match(lines.at(i));
      if (match.hasMatch()) {
        section_start = i;
        section_indent = match.captured(1).size();
        break;
      }
    }

    if (section_start < 0) {
      QMessageBox::warning(this, "保存失败", "未找到 YAML 段: " + section_name);
      return;
    }

    int updated_count = 0;
    const QRegularExpression key_re(QStringLiteral("^(\\s*)([A-Za-z0-9_]+):(.*)$"));
    for (int i = section_start + 1; i < lines.size(); ++i) {
      const QString line = lines.at(i);
      if (line.trimmed().isEmpty()) {
        continue;
      }

      const int current_indent = line.size() - line.trimmed().size();
      if (current_indent <= section_indent) {
        break;
      }

      const auto key_match = key_re.match(line);
      if (!key_match.hasMatch()) {
        continue;
      }

      const QString key = key_match.captured(2);
      if (!values.contains(key)) {
        continue;
      }

      const QString indent = key_match.captured(1);
      const QString tail = key_match.captured(3);
      const int comment_index = tail.indexOf('#');
      const QString comment =
        comment_index >= 0 ? QStringLiteral(" ") + tail.mid(comment_index).trimmed() : QString();
      lines[i] = QStringLiteral("%1%2: %3%4")
        .arg(indent, key, values.value(key), comment);
      ++updated_count;
    }

    if (updated_count == 0) {
      QMessageBox::warning(this, "保存失败", "没有更新任何参数，请检查 YAML 格式");
      return;
    }

    QFileInfo file_info(file_path);
    if (!file_info.isWritable()) {
      QMessageBox::warning(this, "保存失败", "参数文件不可写:\n" + file_path);
      return;
    }

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
      QMessageBox::warning(this, "保存失败", "无法写入参数文件:\n" + file_path);
      return;
    }

    QTextStream writer(&file);
    writer.setCodec("UTF-8");
    writer << lines.join('\n');
    if (had_trailing_newline) {
      writer << '\n';
    }
    file.close();

    status_label_->setText(
      QString("已保存 %1 的 %2 个参数到 YAML").arg(section_name).arg(updated_count));
  }

}  // namespace picker_studio
