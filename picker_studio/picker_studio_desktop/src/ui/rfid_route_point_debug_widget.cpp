#include <algorithm>
#include <filesystem>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <QAbstractItemView>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/string.hpp>
#include <tf2/exceptions.h>
#include <tf2/time.h>
#include <tf2_ros/buffer.h>
#include <tf2_ros/create_timer_ros.h>
#include <tf2_ros/transform_listener.h>
#include <yaml-cpp/yaml.h>

#include "picker_studio/model/rfid_binding_model.hpp"
#include "picker_studio/service/project_paths.hpp"
#include "picker_studio/ui/rfid_route_point_debug_widget.hpp"

namespace picker_studio
{

namespace fs = std::filesystem;

RfidRoutePointDebugWidget::RfidRoutePointDebugWidget(
  QWidget * parent, std::shared_ptr<RosAdapter> ros_adapter)
: QWidget(parent), ros_adapter_(std::move(ros_adapter))
{
  if (!ros_adapter_) {
    ros_adapter_ = std::make_shared<RosAdapter>();
  }
  if (!ros_adapter_->available()) {
    buildUi();
    return;
  }
  node_ = ros_adapter_->node();
  tf_buffer_ = std::make_unique<tf2_ros::Buffer>(node_->get_clock());
  tf_timer_interface_ = std::make_shared<tf2_ros::CreateTimerROS>(
    node_->get_node_base_interface(),
    node_->get_node_timers_interface());
  tf_buffer_->setCreateTimerInterface(tf_timer_interface_);
  tf_listener_ = std::make_unique<tf2_ros::TransformListener>(*tf_buffer_, node_, false);
  buildUi();
  subscribeRfidTopic();
  loadRoadnetFile();
}

RfidRoutePointDebugWidget::~RfidRoutePointDebugWidget() = default;

void RfidRoutePointDebugWidget::buildUi()
  {
    setWindowTitle("RFID路网点调试");
    resize(960, 640);

    auto * root_layout = new QVBoxLayout(this);

    auto * config_group = new QGroupBox("调试配置", this);
    auto * config_layout = new QFormLayout(config_group);

  roadnet_file_edit_ = new QLineEdit(
    QString::fromStdString(ProjectPaths::roadnetFile().string()), this);
    auto * file_layout = new QHBoxLayout();
    file_layout->addWidget(roadnet_file_edit_, 1);
    auto * browse_button = new QPushButton("选择", this);
    auto * load_button = new QPushButton("加载", this);
    auto * save_button = new QPushButton("保存", this);
    file_layout->addWidget(browse_button);
    file_layout->addWidget(load_button);
    file_layout->addWidget(save_button);
    config_layout->addRow("roadnet文件", file_layout);

  rfid_recovery_file_edit_ = new QLineEdit(
    QString::fromStdString(ProjectPaths::resolvedRfidRecoveryFile().string()), this);
    auto * recovery_file_layout = new QHBoxLayout();
    recovery_file_layout->addWidget(rfid_recovery_file_edit_, 1);
    auto * browse_recovery_button = new QPushButton("选择", this);
    recovery_file_layout->addWidget(browse_recovery_button);
    config_layout->addRow("RFID恢复点文件", recovery_file_layout);

    rfid_topic_edit_ = new QLineEdit("/picker_car/rfid_1", this);
    auto * topic_layout = new QHBoxLayout();
    topic_layout->addWidget(rfid_topic_edit_, 1);
    auto * subscribe_button = new QPushButton("订阅", this);
    auto * reset_button = new QPushButton("重置计数", this);
    topic_layout->addWidget(subscribe_button);
    topic_layout->addWidget(reset_button);
    config_layout->addRow("RFID话题", topic_layout);

    current_passageway_spin_ = new QSpinBox(this);
    current_passageway_spin_->setRange(0, 999);
    current_passageway_spin_->setValue(1);
    config_layout->addRow("当前通道", current_passageway_spin_);

    direction_combo_ = new QComboBox(this);
    direction_combo_->addItems({"auto", "forward", "reverse"});
    config_layout->addRow("车头方向", direction_combo_);

    threshold_spin_ = new QSpinBox(this);
    threshold_spin_->setRange(1, 100);
    threshold_spin_->setValue(5);
    config_layout->addRow("提示阈值(次数>)", threshold_spin_);

    map_frame_edit_ = new QLineEdit("map", this);
    base_frame_edit_ = new QLineEdit("base_link", this);
    config_layout->addRow("TF目标坐标系", map_frame_edit_);
    config_layout->addRow("TF车体坐标系", base_frame_edit_);

    root_layout->addWidget(config_group);

    status_label_ = new QLabel("状态: 未加载路网", this);
    current_rfid_label_ = new QLabel("当前RFID: -", this);
    current_count_label_ = new QLabel("连续次数: 0", this);
    paired_route_point_label_ = new QLabel("配对路网点: -", this);
    root_layout->addWidget(status_label_);
    root_layout->addWidget(current_rfid_label_);
    root_layout->addWidget(current_count_label_);
    root_layout->addWidget(paired_route_point_label_);

    auto * pending_group = new QGroupBox("待加入路网点", this);
    auto * pending_layout = new QVBoxLayout(pending_group);
    pending_table_ = new QTableWidget(this);
    pending_table_->setColumnCount(8);
    pending_table_->setHorizontalHeaderLabels(
      {"RFID", "侧别", "X", "Y", "路网边ID", "车头方向", "通道", "次数"});
    pending_table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    pending_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    pending_table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    pending_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pending_layout->addWidget(pending_table_);

    auto * pending_button_layout = new QHBoxLayout();
    pending_button_layout->addStretch(1);
    auto * approve_button = new QPushButton("批准", this);
    auto * ignore_button = new QPushButton("忽略", this);
    pending_button_layout->addWidget(approve_button);
    pending_button_layout->addWidget(ignore_button);
    pending_layout->addLayout(pending_button_layout);
    root_layout->addWidget(pending_group, 1);

    auto * node_group = new QGroupBox("已有路网点", this);
    auto * node_layout = new QVBoxLayout(node_group);
    node_table_ = new QTableWidget(this);
    node_table_->setColumnCount(4);
    node_table_->setHorizontalHeaderLabels({"ID", "X", "Y", "通道"});
    node_table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    node_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    node_table_->setSelectionMode(QAbstractItemView::SingleSelection);
    node_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    node_layout->addWidget(node_table_);
    root_layout->addWidget(node_group, 1);

    connect(browse_button, &QPushButton::clicked, this, [this]() { chooseRoadnetFile(); });
    connect(browse_recovery_button, &QPushButton::clicked, this, [this]() { chooseRfidRecoveryFile(); });
    connect(load_button, &QPushButton::clicked, this, [this]() { loadRoadnetFile(); });
    connect(save_button, &QPushButton::clicked, this, [this]() { saveRoadnetFile(true); });
    connect(subscribe_button, &QPushButton::clicked, this, [this]() { subscribeRfidTopic(); });
    connect(reset_button, &QPushButton::clicked, this, [this]() { resetRfidCount(); });
    connect(approve_button, &QPushButton::clicked, this, [this]() { approvePendingRoutePoints(); });
    connect(ignore_button, &QPushButton::clicked, this, [this]() { ignorePendingRoutePoints(); });
  }

void RfidRoutePointDebugWidget::chooseRoadnetFile()
  {
    const auto filepath = QFileDialog::getOpenFileName(
      this, "选择 roadnet.geojson", roadnet_file_edit_->text(), "GeoJSON (*.geojson)");
    if (!filepath.isEmpty()) {
      roadnet_file_edit_->setText(filepath);
      loadRoadnetFile();
    }
  }

void RfidRoutePointDebugWidget::chooseRfidRecoveryFile()
  {
    const auto filepath = QFileDialog::getSaveFileName(
      this,
      "选择 rfid_recovery_poses.yaml",
      rfid_recovery_file_edit_->text(),
      "YAML (*.yaml *.yml)");
    if (!filepath.isEmpty()) {
      rfid_recovery_file_edit_->setText(filepath);
    }
  }

bool RfidRoutePointDebugWidget::loadRoadnetFile()
  {
    const auto filepath = roadnet_file_edit_->text().trimmed();
    if (filepath.isEmpty()) {
      QMessageBox::warning(this, "加载失败", "请先选择 roadnet.geojson 文件");
      return false;
    }

    if (!fs::exists(filepath.toStdString())) {
      graph_ = RouteGraphModel{};
      loaded_roadnet_file_ = filepath;
      refreshNodeTable();
      status_label_->setText("状态: 文件不存在，将在保存时新建");
      return true;
    }

    std::string error;
    if (!codec_.loadFromFile(filepath.toStdString(), graph_, error)) {
      QMessageBox::warning(this, "加载失败", QString::fromStdString(error));
      return false;
    }

    loaded_roadnet_file_ = filepath;
    refreshNodeTable();
    status_label_->setText(QString("状态: 已加载 %1 个路网点").arg(static_cast<int>(graph_.nodes.size())));
    return true;
  }

bool RfidRoutePointDebugWidget::saveRoadnetFile(const bool show_message)
  {
    const auto filepath = roadnet_file_edit_->text().trimmed();
    if (filepath.isEmpty()) {
      QMessageBox::warning(this, "保存失败", "请先选择 roadnet.geojson 文件");
      return false;
    }

    std::string error;
    if (!codec_.saveToFile(graph_, filepath.toStdString(), error)) {
      QMessageBox::warning(this, "保存失败", QString::fromStdString(error));
      return false;
    }

    status_label_->setText(QString("状态: 已保存 %1 个路网点").arg(static_cast<int>(graph_.nodes.size())));
    loaded_roadnet_file_ = filepath;
    if (show_message) {
      QMessageBox::information(this, "保存完成", "路网文件已保存");
    }
    return true;
  }

bool RfidRoutePointDebugWidget::ensureRoadnetLoaded()
  {
    const auto filepath = roadnet_file_edit_->text().trimmed();
    if (filepath.isEmpty()) {
      QMessageBox::warning(this, "无法添加路网点", "请先选择 roadnet.geojson 文件");
      return false;
    }
    if (loaded_roadnet_file_ == filepath) {
      return true;
    }
    return loadRoadnetFile();
  }

void RfidRoutePointDebugWidget::subscribeRfidTopic()
  {
    const auto topic = rfid_topic_edit_->text().trimmed();
    if (topic.isEmpty()) {
      QMessageBox::warning(this, "订阅失败", "RFID话题不能为空");
      return;
    }

    rfid_subscription_.reset();
    resetRfidCount();
    rfid_subscription_ = node_->create_subscription<std_msgs::msg::String>(
      topic.toStdString(),
      10,
      [this](const std_msgs::msg::String::SharedPtr msg) {
        const auto raw = QString::fromStdString(msg->data);
        QMetaObject::invokeMethod(
          this,
          [this, raw]() { handleRfidMessage(raw); },
          Qt::QueuedConnection);
      });
    status_label_->setText(QString("状态: 已订阅 %1").arg(topic));
  }

void RfidRoutePointDebugWidget::resetRfidCount()
  {
    last_rfid_.clear();
    prompted_rfid_.clear();
    rfid_count_ = 0;
    current_rfid_label_->setText("当前RFID: -");
    current_count_label_->setText("连续次数: 0");
    clearPairedRoutePointDisplay();
  }

void RfidRoutePointDebugWidget::handleRfidMessage(const QString & raw)
  {
    const auto rfid = QString::fromStdString(
      normalizeRfidPayload(raw.toStdString())).trimmed();
    if (rfid.isEmpty()) {
      return;
    }

    if (rfid == last_rfid_) {
      ++rfid_count_;
    } else {
      last_rfid_ = rfid;
      prompted_rfid_.clear();
      rfid_count_ = 1;
      clearPairedRoutePointDisplay();
    }

    current_rfid_label_->setText(QString("当前RFID: %1").arg(rfid));
    current_count_label_->setText(QString("连续次数: %1").arg(rfid_count_));

    if (rfid_count_ > threshold_spin_->value() && prompted_rfid_ != rfid) {
      prompted_rfid_ = rfid;
      if (showExistingRoutePointIfAdded(rfid)) {
        return;
      }
      addPendingRoutePoint(rfid);
    }
  }

bool RfidRoutePointDebugWidget::lookupCurrentPosition(double & x, double & y, QString & error) const
  {
    const auto target_frame = map_frame_edit_->text().trimmed();
    const auto source_frame = base_frame_edit_->text().trimmed();
    if (target_frame.isEmpty() || source_frame.isEmpty()) {
      error = "TF坐标系不能为空";
      return false;
    }

    try {
      const auto transform = tf_buffer_->lookupTransform(
        target_frame.toStdString(),
        source_frame.toStdString(),
        tf2::TimePointZero,
        tf2::durationFromSec(0.2));
      x = transform.transform.translation.x;
      y = transform.transform.translation.y;
      return true;
    } catch (const tf2::TransformException & ex) {
      error = QString("查询TF失败: %1").arg(ex.what());
      return false;
    }
  }

void RfidRoutePointDebugWidget::addPendingRoutePoint(const QString & rfid)
  {
    if (!ensureRoadnetLoaded()) {
      return;
    }

    double x = 0.0;
    double y = 0.0;
    QString error;
    if (!lookupCurrentPosition(x, y, error)) {
      QMessageBox::warning(this, "无法添加路网点", error);
      return;
    }
    const auto * nearest_edge = graph_.findNearestEdge(x, y);
    if (nearest_edge == nullptr) {
      QMessageBox::warning(this, "无法添加RFID恢复点", "当前路网没有端点有效的边");
      return;
    }

    const PendingRoutePoint point{
      rfid,
      currentRfidSide(),
      x,
      y,
      static_cast<int>(nearest_edge->id),
      direction_combo_->currentText(),
      current_passageway_spin_->value(),
      rfid_count_};
    pending_points_.push_back(point);
    refreshPendingTable();
    status_label_->setText(QString("状态: 已加入待处理 RFID %1").arg(rfid));
  }

bool RfidRoutePointDebugWidget::addRoutePoint(const PendingRoutePoint & point)
  {
    RouteNodeModel node;
    node.id = graph_.nextNodeId();
    node.name = QString("rfid_%1").arg(point.rfid).toStdString();
    node.x = point.x;
    node.y = point.y;
    node.passageway_index = point.passageway;
    node.is_public_point = false;
    graph_.nodes.push_back(node);
    return true;
  }

QString RfidRoutePointDebugWidget::currentRfidSide() const
  {
    const QString topic = rfid_topic_edit_->text().trimmed();
    return topic.endsWith("rfid_2") ? QStringLiteral("right") : QStringLiteral("left");
  }

QString RfidRoutePointDebugWidget::routeNodeNameForRfid(const QString & rfid) const
  {
    return QString("rfid_%1").arg(rfid);
  }

void RfidRoutePointDebugWidget::clearPairedRoutePointDisplay()
  {
    paired_route_point_label_->setText("配对路网点: -");
    if (node_table_) {
      node_table_->clearSelection();
    }
  }

bool RfidRoutePointDebugWidget::showExistingRoutePointIfAdded(const QString & rfid)
  {
    if (!ensureRoadnetLoaded()) {
      return false;
    }

    int row = -1;
    QString side;
    QString source;
    if (!findExistingRoutePointForRfid(rfid, row, side, source)) {
      paired_route_point_label_->setText("配对路网点: 未匹配");
      return false;
    }

    const auto & node = graph_.nodes[static_cast<std::size_t>(row)];
    paired_route_point_label_->setText(
      QString("配对路网点: ID %1 | X %2 | Y %3 | 通道 %4 | 侧别 %5")
        .arg(node.id)
        .arg(node.x, 0, 'f', 3)
        .arg(node.y, 0, 'f', 3)
        .arg(node.passageway_index)
        .arg(side.isEmpty() ? QStringLiteral("-") : side));

    node_table_->selectRow(row);
    if (auto * id_item = node_table_->item(row, 0)) {
      node_table_->scrollToItem(id_item, QAbstractItemView::PositionAtCenter);
    }

    status_label_->setText(
      QString("状态: RFID %1 已添加，配对路网点 ID %2（%3）")
        .arg(rfid)
        .arg(node.id)
        .arg(source));
    return true;
  }

bool RfidRoutePointDebugWidget::findExistingRoutePointForRfid(
    const QString & rfid,
    int & row,
    QString & side,
    QString & source) const
  {
    const auto expected_name = routeNodeNameForRfid(rfid).toStdString();
    for (int i = 0; i < static_cast<int>(graph_.nodes.size()); ++i) {
      if (graph_.nodes[static_cast<std::size_t>(i)].name == expected_name) {
        row = i;
        side.clear();
        source = "路网点名称匹配";
        return true;
      }
    }

    double x = 0.0;
    double y = 0.0;
    if (!loadExistingRfidPose(rfid, x, y, side)) {
      return false;
    }

    row = nearestRouteNodeRow(x, y);
    if (row < 0) {
      return false;
    }
    source = "RFID恢复点最近路网点";
    return true;
  }

bool RfidRoutePointDebugWidget::loadExistingRfidPose(const QString & rfid, double & x, double & y, QString & side) const
  {
    const auto filepath = rfid_recovery_file_edit_->text().trimmed();
    if (filepath.isEmpty() || !fs::exists(filepath.toStdString())) {
      return false;
    }

    try {
      const auto root = YAML::LoadFile(filepath.toStdString());
      const auto tag_node = root["rfid_recovery_poses"][rfid.toStdString()];
      if (!tag_node || !tag_node.IsMap()) {
        return false;
      }

      std::vector<QString> sides{currentRfidSide(), QStringLiteral("left"), QStringLiteral("right")};
      sides.erase(std::unique(sides.begin(), sides.end()), sides.end());
      for (const auto & candidate_side : sides) {
        const auto pose = tag_node[candidate_side.toStdString()];
        if (!pose || !pose.IsMap()) {
          continue;
        }
        if (pose["pose_valid"] && !pose["pose_valid"].as<bool>()) {
          continue;
        }
        x = pose["x"].as<double>();
        y = pose["y"].as<double>();
        side = candidate_side;
        return true;
      }
    } catch (const std::exception &) {
      return false;
    }

    return false;
  }

int RfidRoutePointDebugWidget::nearestRouteNodeRow(const double x, const double y) const
  {
    int nearest_row = -1;
    double best_distance_sq = std::numeric_limits<double>::max();
    for (int i = 0; i < static_cast<int>(graph_.nodes.size()); ++i) {
      const auto & node = graph_.nodes[static_cast<std::size_t>(i)];
      const double dx = node.x - x;
      const double dy = node.y - y;
      const double distance_sq = dx * dx + dy * dy;
      if (distance_sq < best_distance_sq) {
        best_distance_sq = distance_sq;
        nearest_row = i;
      }
    }
    return nearest_row;
  }

void RfidRoutePointDebugWidget::approvePendingRoutePoints()
  {
    if (pending_points_.empty()) {
      status_label_->setText("状态: 没有待批准的路网点");
      return;
    }

    if (!ensureRoadnetLoaded()) {
      return;
    }

    if (rfid_recovery_file_edit_->text().trimmed().isEmpty()) {
      QMessageBox::warning(this, "RFID恢复点未保存", "请先选择 rfid_recovery_poses.yaml 文件");
      return;
    }

    const auto rows = selectedPendingRows();
    std::vector<PendingRoutePoint> approved;
    approved.reserve(rows.size());
    for (const int row : rows) {
      approved.push_back(pending_points_[static_cast<std::size_t>(row)]);
    }

    int saved_count = 0;
    for (const auto & point : approved) {
      if (saveRfidRecoveryPose(point, false)) {
        ++saved_count;
        continue;
      }
      status_label_->setText(
        QString("状态: RFID恢复点保存失败，已保存 %1/%2 个")
          .arg(saved_count)
          .arg(static_cast<int>(approved.size())));
      return;
    }

    const auto original_node_count = graph_.nodes.size();
    for (const auto & point : approved) {
      addRoutePoint(point);
    }
    refreshNodeTable();
    if (!saveRoadnetFile(false)) {
      graph_.nodes.resize(original_node_count);
      refreshNodeTable();
      return;
    }

    removePendingRows(rows);
    status_label_->setText(QString("状态: 已批准 %1 个待加入点，RFID恢复点保存 %2 个")
      .arg(static_cast<int>(approved.size()))
      .arg(saved_count));
  }

void RfidRoutePointDebugWidget::ignorePendingRoutePoints()
  {
    if (pending_points_.empty()) {
      status_label_->setText("状态: 没有待忽略的路网点");
      return;
    }

    const auto rows = selectedPendingRows();
    removePendingRows(rows);
    status_label_->setText(QString("状态: 已忽略 %1 个待加入点").arg(static_cast<int>(rows.size())));
  }

std::vector<int> RfidRoutePointDebugWidget::selectedPendingRows() const
  {
    std::vector<int> rows;
    const auto selection = pending_table_->selectionModel()->selectedRows();
    rows.reserve(selection.size());
    for (const auto & index : selection) {
      rows.push_back(index.row());
    }

    if (rows.empty()) {
      rows.reserve(pending_points_.size());
      for (int row = 0; row < static_cast<int>(pending_points_.size()); ++row) {
        rows.push_back(row);
      }
      return rows;
    }

    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    return rows;
  }

void RfidRoutePointDebugWidget::removePendingRows(std::vector<int> rows)
  {
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (const int row : rows) {
      if (row < 0 || row >= static_cast<int>(pending_points_.size())) {
        continue;
      }
      pending_points_.erase(pending_points_.begin() + row);
    }
    refreshPendingTable();
  }

bool RfidRoutePointDebugWidget::saveRfidRecoveryPose(const PendingRoutePoint & point, const bool update_status)
  {
    return saveRfidRecoveryPose(
      point.rfid, point.side, point.x, point.y, point.edge_id, point.direction,
      point.passageway, update_status);
  }

bool RfidRoutePointDebugWidget::saveRfidRecoveryPose(
    const QString & rfid,
    const QString & side,
    const double x,
    const double y,
    const int edge_id,
    const QString & direction,
    const int passageway,
    const bool update_status)
  {
    const auto filepath = rfid_recovery_file_edit_->text().trimmed();
    if (filepath.isEmpty()) {
      QMessageBox::warning(this, "RFID恢复点未保存", "请先选择 rfid_recovery_poses.yaml 文件");
      return false;
    }

    try {
      YAML::Node root;
      if (fs::exists(filepath.toStdString())) {
        root = YAML::LoadFile(filepath.toStdString());
      }
      if (!root["rfid_recovery_poses"] || !root["rfid_recovery_poses"].IsMap()) {
        root["rfid_recovery_poses"] = YAML::Node(YAML::NodeType::Map);
      }

      YAML::Node pose;
      pose["pose_valid"] = true;
      pose["frame_id"] = map_frame_edit_->text().trimmed().toStdString();
      pose["child_frame_id"] = base_frame_edit_->text().trimmed().toStdString();
      pose["x"] = x;
      pose["y"] = y;
      pose["edge_id"] = edge_id;
      pose["direction"] = direction.toStdString();
      const auto stamp = node_->now();
      pose["stamp"]["sec"] = static_cast<int>(stamp.seconds());
      pose["stamp"]["nanosec"] = static_cast<unsigned int>(stamp.nanoseconds() % 1000000000ULL);
      pose["source"] = "learned_from_slam";
      pose["sample_count"] = 1;
      pose["zone"] = QString("passageway_%1").arg(passageway).toStdString();

      root["rfid_recovery_poses"][rfid.toStdString()][side.toStdString()] = pose;

      const fs::path target(filepath.toStdString());
      if (!target.parent_path().empty()) {
        fs::create_directories(target.parent_path());
      }
      YAML::Emitter emitter;
      emitter << root;
      std::ofstream output(filepath.toStdString(), std::ios::out | std::ios::trunc);
      output << emitter.c_str();
      output << '\n';
      if (!output.good()) {
        QMessageBox::warning(this, "RFID恢复点保存失败", "写入文件失败");
        return false;
      }
    } catch (const std::exception & ex) {
      QMessageBox::warning(this, "RFID恢复点保存失败", QString::fromUtf8(ex.what()));
      return false;
    }

    if (update_status) {
      status_label_->setText(QString("状态: 已添加路网点并保存 RFID 恢复点 %1/%2").arg(rfid, side));
    }
    return true;
  }

void RfidRoutePointDebugWidget::refreshPendingTable()
  {
    pending_table_->setRowCount(static_cast<int>(pending_points_.size()));
    for (int row = 0; row < static_cast<int>(pending_points_.size()); ++row) {
      const auto & point = pending_points_[static_cast<std::size_t>(row)];
      pending_table_->setItem(row, 0, new QTableWidgetItem(point.rfid));
      pending_table_->setItem(row, 1, new QTableWidgetItem(point.side));
      pending_table_->setItem(row, 2, new QTableWidgetItem(QString::number(point.x, 'f', 3)));
      pending_table_->setItem(row, 3, new QTableWidgetItem(QString::number(point.y, 'f', 3)));
      pending_table_->setItem(row, 4, new QTableWidgetItem(QString::number(point.edge_id)));
      pending_table_->setItem(row, 5, new QTableWidgetItem(point.direction));
      pending_table_->setItem(row, 6, new QTableWidgetItem(QString::number(point.passageway)));
      pending_table_->setItem(row, 7, new QTableWidgetItem(QString::number(point.count)));
    }
  }

void RfidRoutePointDebugWidget::refreshNodeTable()
  {
    node_table_->setRowCount(static_cast<int>(graph_.nodes.size()));
    for (int row = 0; row < static_cast<int>(graph_.nodes.size()); ++row) {
      const auto & node = graph_.nodes[static_cast<std::size_t>(row)];
      node_table_->setItem(row, 0, new QTableWidgetItem(QString::number(node.id)));
      node_table_->setItem(row, 1, new QTableWidgetItem(QString::number(node.x, 'f', 3)));
      node_table_->setItem(row, 2, new QTableWidgetItem(QString::number(node.y, 'f', 3)));
      node_table_->setItem(row, 3, new QTableWidgetItem(QString::number(node.passageway_index)));
    }
  }

}  // namespace picker_studio
