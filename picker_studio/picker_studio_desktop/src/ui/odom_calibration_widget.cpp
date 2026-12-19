#include "picker_studio/ui/odom_calibration_widget.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <sstream>
#include <system_error>

#include <QDateTime>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QTimer>
#include <QTextEdit>
#include <QVBoxLayout>

#include <tf2/exceptions.h>
#include <tf2/time.h>
#include <tf2/LinearMath/Matrix3x3.h>
#include <tf2/LinearMath/Quaternion.h>
#include <tf2/LinearMath/Transform.h>
#include <tf2/LinearMath/Vector3.h>

#include "picker_studio/service/project_paths.hpp"

namespace picker_studio
{
namespace
{

constexpr double kMinTravelM = 0.15;
constexpr int kMinSamples = 6;

double clampFinite(const double value, const double lower, const double upper)
{
  return std::isfinite(value) ? std::clamp(value, lower, upper) : lower;
}

}  // namespace

OdomCalibrationWidget::OdomCalibrationWidget(
  QWidget * parent, std::shared_ptr<RosAdapter> ros_adapter)
: QWidget(parent), ros_adapter_(std::move(ros_adapter))
{
  if (!ros_adapter_) {
    ros_adapter_ = std::make_shared<RosAdapter>();
  }
  buildUi();
  setupRos();
}

OdomCalibrationWidget::~OdomCalibrationWidget() = default;

void OdomCalibrationWidget::buildUi()
{
  auto * root = new QVBoxLayout(this);

  auto * state_group = new QGroupBox("数据状态", this);
  auto * state_layout = new QGridLayout(state_group);
  map_state_label_ = new QLabel("地图: 等待 /map", state_group);
  scan_state_label_ = new QLabel("激光: 等待 /scan_filtered", state_group);
  odom_state_label_ = new QLabel("里程计: 等待", state_group);
  chassis_feedback_label_ = new QLabel("底盘反馈: 等待 /picker_car/wheel_feedback", state_group);
  feedback_time_label_ = new QLabel("反馈时间戳: --", state_group);
  capture_state_label_ = new QLabel("采集状态: 未开始", state_group);
  status_label_ = new QLabel("准备就绪", this);
  status_label_->setWordWrap(true);
  state_layout->addWidget(map_state_label_, 0, 0);
  state_layout->addWidget(scan_state_label_, 0, 1);
  state_layout->addWidget(odom_state_label_, 1, 0);
  state_layout->addWidget(capture_state_label_, 1, 1);
  state_layout->addWidget(chassis_feedback_label_, 2, 0, 1, 2);
  state_layout->addWidget(feedback_time_label_, 3, 0, 1, 2);
  root->addWidget(state_group);

  auto * instructions = new QLabel(
    "先暂停建图并关闭激光定位，保持地图不变；让机器人正对直墙后点击“开始采集”，直线前进至少 0.15 m，"
    "停车后点击“停止并计算”。匹配使用冻结的 /map 和实时激光，不会自动控制底盘。",
    this);
  instructions->setWordWrap(true);
  root->addWidget(instructions);

  auto * mapping_group = new QGroupBox("建图控制", this);
  auto * mapping_layout = new QGridLayout(mapping_group);
  mapping_state_label_ = new QLabel("建图状态: 正在查询", mapping_group);
  pause_mapping_button_ = new QPushButton("暂停建图", mapping_group);
  start_mapping_button_ = new QPushButton("开始建图", mapping_group);
  clear_map_button_ = new QPushButton("清除当前地图", mapping_group);
  pause_mapping_button_->setEnabled(false);
  start_mapping_button_->setEnabled(false);
  clear_map_button_->setEnabled(false);
#if !PICKER_STUDIO_HAS_CLEAR_MAP
  clear_map_button_->setToolTip("本机 slam_toolbox 未提供 ClearMap 服务接口");
#endif
  mapping_layout->addWidget(mapping_state_label_, 0, 0, 1, 2);
  mapping_layout->addWidget(pause_mapping_button_, 1, 0);
  mapping_layout->addWidget(start_mapping_button_, 1, 1);
  mapping_layout->addWidget(clear_map_button_, 1, 2);
  root->addWidget(mapping_group);

  auto * control_group = new QGroupBox("里程计校准", this);
  auto * control_layout = new QGridLayout(control_group);
  start_button_ = new QPushButton("开始采集", control_group);
  finish_button_ = new QPushButton("停止并计算", control_group);
  apply_button_ = new QPushButton("应用 vx_factor", control_group);
  finish_button_->setEnabled(false);
  apply_button_->setEnabled(false);
  current_factor_label_ = new QLabel("当前 vx_factor: --", control_group);
  result_label_ = new QLabel("建议 vx_factor: --", control_group);
  confidence_label_ = new QLabel("匹配置信度: --", control_group);
  result_label_->setWordWrap(true);
  control_layout->addWidget(start_button_, 0, 0);
  control_layout->addWidget(finish_button_, 0, 1);
  control_layout->addWidget(apply_button_, 0, 2);
  control_layout->addWidget(current_factor_label_, 1, 0, 1, 2);
  control_layout->addWidget(result_label_, 2, 0, 1, 3);
  control_layout->addWidget(confidence_label_, 3, 0, 1, 3);
  root->addWidget(control_group);
  root->addWidget(status_label_);

  auto * log_group = new QGroupBox("校准日志", this);
  auto * log_layout = new QVBoxLayout(log_group);
  log_text_ = new QTextEdit(log_group);
  log_text_->setReadOnly(true);
  log_layout->addWidget(log_text_);
  root->addWidget(log_group, 1);

  connect(start_button_, &QPushButton::clicked, this, [this]() {startCapture();});
  connect(finish_button_, &QPushButton::clicked, this, [this]() {finishCapture();});
  connect(apply_button_, &QPushButton::clicked, this, [this]() {applyFactor();});
  connect(pause_mapping_button_, &QPushButton::clicked, this,
    [this]() {refreshMappingState(true);});
  connect(start_mapping_button_, &QPushButton::clicked, this,
    [this]() {refreshMappingState(false);});
  connect(clear_map_button_, &QPushButton::clicked, this,
    [this]() {clearCurrentMap();});
  auto * mapping_state_timer = new QTimer(this);
  mapping_state_timer->setInterval(2000);
  connect(mapping_state_timer, &QTimer::timeout, this, [this]() {
    if (!mapping_query_pending_ && !mapping_control_pending_) {
      refreshMappingState();
    }
  });
  mapping_state_timer->start();
}

void OdomCalibrationWidget::setupRos()
{
  if (!ros_adapter_ || !ros_adapter_->available()) {
    setStatus("ROS 未运行");
    return;
  }

  node_ = ros_adapter_->node();
  map_topic_ = node_->declare_parameter<std::string>("map_topic", "/map");
  scan_topic_ = node_->declare_parameter<std::string>("scan_topic", "/scan_filtered");
  odom_topic_ = node_->declare_parameter<std::string>("odom_topic", "/picker_car/odom");
  map_frame_ = node_->declare_parameter<std::string>("map_frame", "map");
  base_frame_ = node_->declare_parameter<std::string>("base_frame", "base_link");
  config_file_ = node_->declare_parameter<std::string>(
    "config_file", (ProjectPaths::configRoot() / "vehicle/driver/pconfig.cfg").string());
  search_range_m_ = clampFinite(node_->declare_parameter<double>("search_range_m", 0.5), 0.05, 2.0);
  score_threshold_ = clampFinite(node_->declare_parameter<double>("score_threshold", 0.25), 0.05, 1.0);
  max_scan_points_ = static_cast<int>(std::clamp(
      node_->declare_parameter<int>("max_scan_points", 180), std::int64_t{40}, std::int64_t{720}));
  const auto pause_service = node_->declare_parameter<std::string>(
    "pause_mapping_service", "/slam_toolbox/pause_new_measurements");
  const auto parameter_service = node_->declare_parameter<std::string>(
    "mapping_parameter_service", "/slam_toolbox/get_parameters");
  pause_mapping_client_ = node_->create_client<slam_toolbox::srv::Pause>(pause_service);
#if PICKER_STUDIO_HAS_CLEAR_MAP
  const auto clear_map_service = node_->declare_parameter<std::string>(
    "clear_map_service", "/slam_toolbox/clear_map");
  clear_map_client_ = node_->create_client<slam_toolbox::srv::ClearMap>(clear_map_service);
#endif
  get_mapping_state_client_ =
    node_->create_client<rcl_interfaces::srv::GetParameters>(parameter_service);

  double factor = 1.0;
  QString factor_error;
  if (loadCurrentFactor(factor, factor_error)) {
    current_factor_ = factor;
  } else {
    appendLog("读取当前 vx_factor 失败: " + factor_error);
  }

  tf_buffer_ = std::make_unique<tf2_ros::Buffer>(node_->get_clock());
  tf_listener_ = std::make_unique<tf2_ros::TransformListener>(*tf_buffer_, node_, true);

  map_sub_ = node_->create_subscription<nav_msgs::msg::OccupancyGrid>(
    map_topic_, rclcpp::QoS(1).reliable().transient_local(),
    [this](const nav_msgs::msg::OccupancyGrid::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      map_ = msg;
      QMetaObject::invokeMethod(this, [this, msg]() {
        map_state_label_->setText(QString("地图: 已接收 %1x%2，分辨率 %3 m")
          .arg(msg->info.width).arg(msg->info.height).arg(msg->info.resolution, 0, 'f', 3));
      }, Qt::QueuedConnection);
    });

  odom_sub_ = node_->create_subscription<nav_msgs::msg::Odometry>(
    odom_topic_, 10,
    [this](const nav_msgs::msg::Odometry::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      latest_odom_ = msg;
      QMetaObject::invokeMethod(this, [this, msg]() {
        odom_state_label_->setText(QString("里程计 (%1): x=%2 y=%3")
          .arg(QString::fromStdString(odom_topic_))
          .arg(msg->pose.pose.position.x, 0, 'f', 3)
          .arg(msg->pose.pose.position.y, 0, 'f', 3));
      }, Qt::QueuedConnection);
    });

  wheel_feedback_sub_ = node_->create_subscription<picker_interfaces::msg::DriveWheelFeedback>(
    "/picker_car/wheel_feedback", 10,
    [this](const picker_interfaces::msg::DriveWheelFeedback::ConstSharedPtr msg) {
      const auto stamp = rclcpp::Time(msg->header.stamp);
      const auto stamp_ns = stamp.nanoseconds();
      const QString timestamp = stamp.nanoseconds() == 0 ?
        QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz") :
        QString("%1.%2 (ROS)").arg(stamp_ns / 1000000000LL)
        .arg(stamp_ns % 1000000000LL, 9, 10, QLatin1Char('0'));
      QMetaObject::invokeMethod(this, [this, timestamp, msg]() {
        chassis_feedback_label_->setText(QString(
          "底盘反馈: 左轮 %1 mm/s，右轮 %2 mm/s；编码器 L=%3 R=%4；底盘比例 vx_factor=%5")
          .arg(msg->left_velocity_mm_s).arg(msg->right_velocity_mm_s)
          .arg(msg->left_encoder).arg(msg->right_encoder)
          .arg(current_factor_, 0, 'f', 6));
        feedback_time_label_->setText("底盘反馈时间戳: " + timestamp);
      }, Qt::QueuedConnection);
    });

  scan_sub_ = node_->create_subscription<sensor_msgs::msg::LaserScan>(
    scan_topic_, rclcpp::SensorDataQoS(),
    [this](const sensor_msgs::msg::LaserScan::ConstSharedPtr msg) {
      scan_count_++;
      if (scan_count_.load() % 10 == 0) {
        const int count = scan_count_.load();
        QMetaObject::invokeMethod(this, [this, count]() {
          scan_state_label_->setText(QString("激光: 已接收 %1 帧").arg(count));
        }, Qt::QueuedConnection);
      }
      if (!capturing_.load()) {
        return;
      }

      nav_msgs::msg::OccupancyGrid::ConstSharedPtr map;
      nav_msgs::msg::Odometry::ConstSharedPtr odom;
      {
        std::lock_guard<std::mutex> lock(data_mutex_);
        map = map_;
        odom = latest_odom_;
      }
      if (!map || !odom || msg->header.frame_id.empty()) {
        return;
      }

      try {
        const auto stamp = rclcpp::Time(msg->header.stamp);
        const auto laser_transform = tf_buffer_->lookupTransform(
          map_frame_, msg->header.frame_id, stamp, tf2::durationFromSec(0.02));
        const auto base_transform = tf_buffer_->lookupTransform(
          map_frame_, base_frame_, stamp, tf2::durationFromSec(0.02));
        double correction = 0.0;
        double score = 0.0;
        if (!estimateCorrection(*msg, laser_transform, base_transform, correction, score)) {
          return;
        }

        ScanSample sample;
        sample.odom.x = odom->pose.pose.position.x;
        sample.odom.y = odom->pose.pose.position.y;
        sample.odom.yaw = yawFromQuaternion(odom->pose.pose.orientation);
        sample.correction = correction;
        sample.score = score;
        sample.stamp_ns = stamp.nanoseconds();
        {
          std::lock_guard<std::mutex> lock(data_mutex_);
          samples_.push_back(sample);
          if (samples_.size() > 2000U) {
            samples_.erase(samples_.begin(), samples_.begin() + 500);
          }
        }
        matched_count_++;
        if (matched_count_.load() % 20 == 0) {
          const int count = matched_count_.load();
          QMetaObject::invokeMethod(this, [this, count]() {
            if (capturing_.load()) {
              capture_state_label_->setText(QString("采集状态: 采集中，有效匹配 %1 帧").arg(count));
            }
          }, Qt::QueuedConnection);
        }
      } catch (const tf2::TransformException &) {
        // TF 在暂停定位切换期间可能暂时不可用，下一帧继续尝试。
      }
    });

  current_factor_label_->setText(QString("当前 vx_factor: %1").arg(current_factor_, 0, 'f', 6));
  setStatus("等待地图、激光和里程计数据");
  refreshMappingState();
}

void OdomCalibrationWidget::refreshMappingState(const std::optional<bool> requested_pause)
{
  if (mapping_query_pending_ || mapping_control_pending_) {
    return;
  }
  if (!get_mapping_state_client_ || !get_mapping_state_client_->service_is_ready()) {
    mapping_state_known_ = false;
    mapping_state_label_->setText("建图状态: SLAM 参数服务不可用");
    setMappingControlsEnabled(false);
    return;
  }
  auto request = std::make_shared<rcl_interfaces::srv::GetParameters::Request>();
  request->names.push_back("paused_new_measurements");
#if PICKER_STUDIO_HAS_CLEAR_MAP
  request->names.push_back("clear_map_supported");
#endif
  mapping_query_pending_ = true;
  if (requested_pause.has_value()) {
    setMappingControlsEnabled(false);
  }
  get_mapping_state_client_->async_send_request(request,
    [this, requested_pause](rclcpp::Client<rcl_interfaces::srv::GetParameters>::SharedFuture future) {
      try {
        const auto response = future.get();
        if (response->values.empty() ||
          response->values.front().type != rcl_interfaces::msg::ParameterType::PARAMETER_BOOL)
        {
          QMetaObject::invokeMethod(this, [this]() {
            mapping_query_pending_ = false;
            mapping_state_known_ = false;
            mapping_state_label_->setText("建图状态: 无法读取 SLAM 状态");
            setMappingControlsEnabled(false);
          }, Qt::QueuedConnection);
          return;
        }
        const bool paused = response->values.front().bool_value;
        const bool clear_supported = response->values.size() > 1 &&
          response->values[1].type == rcl_interfaces::msg::ParameterType::PARAMETER_BOOL &&
          response->values[1].bool_value;
        QMetaObject::invokeMethod(this, [this, paused, clear_supported, requested_pause]() {
          mapping_query_pending_ = false;
          mapping_paused_ = paused;
          clear_map_supported_ = clear_supported;
          mapping_state_known_ = true;
          if (!pause_mapping_client_->service_is_ready()) {
            mapping_state_known_ = false;
            mapping_state_label_->setText(QString("建图控制服务未连接: %1，正在重试")
              .arg(pause_mapping_client_->get_service_name()));
            setMappingControlsEnabled(false);
            return;
          }
          mapping_state_label_->setText(paused ? "建图状态: 已暂停" : "建图状态: 正在建图");
          setMappingControlsEnabled(true);
#if PICKER_STUDIO_HAS_CLEAR_MAP
          clear_map_button_->setToolTip(clear_supported ? "清除在线建图地图" :
            "当前节点不支持清图，请使用在线异步建图模式");
          if (!clear_supported) {
            mapping_state_label_->setText(paused ?
              "SLAM 已暂停；当前节点不支持清图" : "SLAM 正在运行；当前节点不支持清图");
          }
#endif
          if (requested_pause.has_value()) {
            setMappingPaused(*requested_pause);
          }
        }, Qt::QueuedConnection);
      } catch (const std::exception &) {
        QMetaObject::invokeMethod(this, [this]() {
          mapping_query_pending_ = false;
          mapping_state_known_ = false;
          mapping_state_label_->setText("建图状态: 查询失败");
          setMappingControlsEnabled(false);
        }, Qt::QueuedConnection);
      }
    });
}

void OdomCalibrationWidget::setMappingPaused(const bool paused)
{
  if (!mapping_state_known_ || !pause_mapping_client_ ||
    !pause_mapping_client_->service_is_ready())
  {
    mapping_state_known_ = false;
    mapping_state_label_->setText("建图控制服务未连接，正在重试连接 slam_toolbox");
    setMappingControlsEnabled(false);
    return;
  }
  if (mapping_paused_ == paused) {
    return;
  }
  mapping_control_pending_ = true;
  setMappingControlsEnabled(false);
  mapping_state_label_->setText(paused ? "建图状态: 正在暂停..." : "建图状态: 正在恢复...");
  auto request = std::make_shared<slam_toolbox::srv::Pause::Request>();
  pause_mapping_client_->async_send_request(request,
    [this](rclcpp::Client<slam_toolbox::srv::Pause>::SharedFuture future) {
      try {
        const auto response = future.get();
        QMetaObject::invokeMethod(this, [this, success = response->status]() {
          mapping_control_pending_ = false;
          if (!success) {
            mapping_state_known_ = false;
            mapping_state_label_->setText("建图状态: SLAM 未接受控制请求");
            setMappingControlsEnabled(false);
            return;
          }
          refreshMappingState();
        }, Qt::QueuedConnection);
      } catch (const std::exception &) {
        QMetaObject::invokeMethod(this, [this]() {
          mapping_control_pending_ = false;
          mapping_state_known_ = false;
          mapping_state_label_->setText("建图状态: 控制请求失败");
          setMappingControlsEnabled(false);
          refreshMappingState();
        }, Qt::QueuedConnection);
      }
    });
}

void OdomCalibrationWidget::clearCurrentMap()
{
#if PICKER_STUDIO_HAS_CLEAR_MAP
  if (mapping_control_pending_ || mapping_query_pending_) {
    return;
  }
  if (!clear_map_supported_) {
    setStatus("当前 SLAM 节点不支持清图，请使用在线异步建图模式");
    return;
  }
  if (QMessageBox::question(
      this, "清除当前地图",
      "将清空 slam_toolbox 当前位姿图和地图，并自动暂停接收新激光数据，确定继续吗？",
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
  {
    return;
  }
  if (!clear_map_client_ || !clear_map_client_->service_is_ready()) {
    mapping_state_label_->setText("清图服务不可用，请确认 slam_toolbox 已更新");
    return;
  }
  mapping_control_pending_ = true;
  setMappingControlsEnabled(false);
  mapping_state_label_->setText("建图状态: 正在清除地图...");
  auto request = std::make_shared<slam_toolbox::srv::ClearMap::Request>();
  clear_map_client_->async_send_request(request,
    [this](rclcpp::Client<slam_toolbox::srv::ClearMap>::SharedFuture future) {
      try {
        const auto response = future.get();
        QMetaObject::invokeMethod(this, [this, success = response->status,
          message = QString::fromStdString(response->message)]() {
          mapping_control_pending_ = false;
          if (success) {
            capturing_ = false;
            {
              std::lock_guard<std::mutex> lock(data_mutex_);
              samples_.clear();
            }
            suggested_factor_ = 0.0;
            start_button_->setEnabled(true);
            finish_button_->setEnabled(false);
            apply_button_->setEnabled(false);
            capture_state_label_->setText("采集状态: 地图已清除，请重新采集");
            result_label_->setText("建议 vx_factor: --");
            mapping_paused_ = true;
            mapping_state_known_ = true;
            mapping_state_label_->setText("建图状态: 地图已清除，已暂停");
            setMappingControlsEnabled(true);
          } else {
            mapping_state_label_->setText("建图状态: 清图请求被拒绝");
            appendLog(message);
            setMappingControlsEnabled(true);
          }
        }, Qt::QueuedConnection);
      } catch (const std::exception &) {
        QMetaObject::invokeMethod(this, [this]() {
          mapping_control_pending_ = false;
          mapping_state_label_->setText("建图状态: 清图请求失败");
          clear_map_button_->setEnabled(true);
        }, Qt::QueuedConnection);
      }
    });
#else
  setStatus("本机 slam_toolbox 未提供 ClearMap 服务接口");
#endif
}

void OdomCalibrationWidget::setMappingControlsEnabled(const bool enabled)
{
  pause_mapping_button_->setEnabled(enabled && mapping_state_known_ && !mapping_paused_);
  start_mapping_button_->setEnabled(enabled && mapping_state_known_ && mapping_paused_);
#if PICKER_STUDIO_HAS_CLEAR_MAP
  clear_map_button_->setEnabled(enabled && mapping_state_known_ && clear_map_supported_ &&
    clear_map_client_ && clear_map_client_->service_is_ready());
#endif
}

void OdomCalibrationWidget::startCapture()
{
  bool ready = false;
  {
    std::lock_guard<std::mutex> lock(data_mutex_);
    ready = static_cast<bool>(map_) && static_cast<bool>(latest_odom_);
  }
  if (!ready) {
    QMessageBox::warning(this, "无法开始", "尚未收到地图或里程计数据");
    return;
  }
  {
    std::lock_guard<std::mutex> lock(data_mutex_);
    samples_.clear();
  }
  matched_count_ = 0;
  suggested_factor_ = 0.0;
  displacement_m_ = 0.0;
  correction_m_ = 0.0;
  confidence_ = 0.0;
  capturing_ = true;
  start_button_->setEnabled(false);
  finish_button_->setEnabled(true);
  apply_button_->setEnabled(false);
  capture_state_label_->setText("采集状态: 采集中");
  result_label_->setText("建议 vx_factor: 等待停止");
  confidence_label_->setText("匹配置信度: 采集中");
  appendLog("开始采集。请在暂停激光定位后驾驶机器人直行或倒车。");
}

void OdomCalibrationWidget::finishCapture()
{
  capturing_ = false;
  start_button_->setEnabled(true);
  finish_button_->setEnabled(false);

  std::vector<ScanSample> samples;
  {
    std::lock_guard<std::mutex> lock(data_mutex_);
    samples = samples_;
  }
  if (samples.size() < static_cast<std::size_t>(kMinSamples)) {
    capture_state_label_->setText("采集状态: 数据不足");
    setStatus("有效激光匹配样本不足");
    return;
  }

  const std::size_t window = std::min<std::size_t>(20U, samples.size() / 3U);
  std::vector<double> start_corrections;
  std::vector<double> end_corrections;
  std::vector<double> scores;
  start_corrections.reserve(window);
  end_corrections.reserve(window);
  for (std::size_t i = 0; i < window; ++i) {
    start_corrections.push_back(samples[i].correction);
    end_corrections.push_back(samples[samples.size() - window + i].correction);
    scores.push_back(samples[i].score);
    scores.push_back(samples[samples.size() - window + i].score);
  }

  const auto & start = samples.front().odom;
  const auto & finish = samples.back().odom;
  const double dx = finish.x - start.x;
  const double dy = finish.y - start.y;
  displacement_m_ = dx * std::cos(start.yaw) + dy * std::sin(start.yaw);
  correction_m_ = median(end_corrections) - median(start_corrections);
  confidence_ = scores.empty() ? 0.0 :
    std::accumulate(scores.begin(), scores.end(), 0.0) / static_cast<double>(scores.size());

  if (std::abs(displacement_m_) < kMinTravelM) {
    capture_state_label_->setText("采集状态: 位移不足");
    setStatus("前后里程计位移不足 0.15 m，无法计算 vx_factor");
    return;
  }
  if (confidence_ < score_threshold_) {
    capture_state_label_->setText("采集状态: 匹配质量不足");
    setStatus("激光与地图匹配置信度不足");
    return;
  }

  const double actual_displacement = displacement_m_ + correction_m_;
  suggested_factor_ = current_factor_ * actual_displacement / displacement_m_;
  if (!std::isfinite(suggested_factor_) || suggested_factor_ <= 0.05 || suggested_factor_ > 5.0) {
    capture_state_label_->setText("采集状态: 结果异常");
    setStatus("计算出的 vx_factor 超出合理范围");
    return;
  }

  capture_state_label_->setText("采集状态: 计算完成");
  const auto start_stamp = rclcpp::Time(samples.front().stamp_ns, RCL_ROS_TIME).seconds();
  const auto end_stamp = rclcpp::Time(samples.back().stamp_ns, RCL_ROS_TIME).seconds();
  result_label_->setText(QString("建议 vx_factor: %1（当前 %2）\n里程计位移 %3 m，地图修正 %4 m\n采集时间戳: %5 → %6 (ROS)")
    .arg(suggested_factor_, 0, 'f', 6)
    .arg(current_factor_, 0, 'f', 6)
    .arg(displacement_m_, 0, 'f', 3)
    .arg(correction_m_, 0, 'f', 3)
    .arg(start_stamp, 0, 'f', 3)
    .arg(end_stamp, 0, 'f', 3));
  confidence_label_->setText(QString("匹配置信度: %1，样本 %2")
    .arg(confidence_, 0, 'f', 3).arg(samples.size()));
  apply_button_->setEnabled(true);
  appendLog(QString("计算完成: vx_factor=%1, 实际位移=%2 m, 采集时间戳 %3 → %4 (ROS)")
    .arg(suggested_factor_, 0, 'f', 6).arg(actual_displacement, 0, 'f', 3)
    .arg(start_stamp, 0, 'f', 3).arg(end_stamp, 0, 'f', 3));
  setStatus("vx_factor 已计算，请确认后应用");
}

void OdomCalibrationWidget::applyFactor()
{
  if (suggested_factor_ <= 0.0) {
    return;
  }
  if (QMessageBox::question(
      this, "应用里程计参数",
      QString("将把 odom_node_vx_factor 写为 %1，重启里程计节点后生效，继续吗？")
      .arg(suggested_factor_, 0, 'f', 6),
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
    return;
  }

  QString error;
  if (!saveFactor(suggested_factor_, error)) {
    QMessageBox::warning(this, "写入失败", error);
    setStatus("vx_factor 写入失败");
    return;
  }
  current_factor_ = suggested_factor_;
  current_factor_label_->setText(QString("当前 vx_factor: %1").arg(current_factor_, 0, 'f', 6));
  apply_button_->setEnabled(false);
  appendLog("vx_factor 已写入配置，重启 picker_odom_node 后生效。");
  setStatus("vx_factor 已应用");
}

void OdomCalibrationWidget::setStatus(const QString & text)
{
  if (status_label_) {
    status_label_->setText(text);
  }
}

bool OdomCalibrationWidget::estimateCorrection(
  const sensor_msgs::msg::LaserScan & scan,
  const geometry_msgs::msg::TransformStamped & laser_transform,
  const geometry_msgs::msg::TransformStamped & base_transform,
  double & correction,
  double & score) const
{
  nav_msgs::msg::OccupancyGrid::ConstSharedPtr map;
  {
    std::lock_guard<std::mutex> lock(data_mutex_);
    map = map_;
  }
  if (!map || map->info.resolution <= 0.0) {
    return false;
  }

  const double base_yaw = yawFromQuaternion(base_transform.transform.rotation);
  const double cos_yaw = std::cos(base_yaw);
  const double sin_yaw = std::sin(base_yaw);
  const double step = std::clamp(static_cast<double>(map->info.resolution) * 0.5, 0.005, 0.03);
  const int point_stride = std::max(1, static_cast<int>(scan.ranges.size()) / max_scan_points_);
  const tf2::Quaternion rotation(
    laser_transform.transform.rotation.x,
    laser_transform.transform.rotation.y,
    laser_transform.transform.rotation.z,
    laser_transform.transform.rotation.w);
  const tf2::Matrix3x3 matrix(rotation);

  std::vector<std::pair<double, double>> points;
  for (std::size_t i = 0; i < scan.ranges.size(); i += static_cast<std::size_t>(point_stride)) {
    const double range = scan.ranges[i];
    if (!std::isfinite(range) || range < scan.range_min || range > scan.range_max) {
      continue;
    }
    const double angle = scan.angle_min + static_cast<double>(i) * scan.angle_increment;
    if (std::abs(angle) > 2.7) {
      continue;
    }
    const tf2::Vector3 point = matrix * tf2::Vector3(
      range * std::cos(angle), range * std::sin(angle), 0.0);
    points.emplace_back(
      laser_transform.transform.translation.x + point.x(),
      laser_transform.transform.translation.y + point.y());
  }
  if (points.size() < 20U) {
    return false;
  }

  double best_score = -1.0;
  double best_correction = 0.0;
  for (double candidate = -search_range_m_; candidate <= search_range_m_ + step * 0.5; candidate += step) {
    int hits = 0;
    for (const auto & point : points) {
      if (isOccupied(point.first + candidate * cos_yaw, point.second + candidate * sin_yaw)) {
        ++hits;
      }
    }
    const double candidate_score = static_cast<double>(hits) / static_cast<double>(points.size());
    if (candidate_score > best_score) {
      best_score = candidate_score;
      best_correction = candidate;
    }
  }
  if (best_score < score_threshold_) {
    return false;
  }
  correction = best_correction;
  score = best_score;
  return true;
}

bool OdomCalibrationWidget::isOccupied(const double x, const double y) const
{
  nav_msgs::msg::OccupancyGrid::ConstSharedPtr map;
  {
    std::lock_guard<std::mutex> lock(data_mutex_);
    map = map_;
  }
  if (!map || map->info.resolution <= 0.0) {
    return false;
  }

  const double origin_yaw = yawFromQuaternion(map->info.origin.orientation);
  const double dx = x - map->info.origin.position.x;
  const double dy = y - map->info.origin.position.y;
  const double map_x = std::cos(origin_yaw) * dx + std::sin(origin_yaw) * dy;
  const double map_y = -std::sin(origin_yaw) * dx + std::cos(origin_yaw) * dy;
  const int gx = static_cast<int>(std::floor(map_x / map->info.resolution));
  const int gy = static_cast<int>(std::floor(map_y / map->info.resolution));
  if (gx < 0 || gy < 0 || gx >= static_cast<int>(map->info.width) ||
    gy >= static_cast<int>(map->info.height)) {
    return false;
  }

  for (int oy = -1; oy <= 1; ++oy) {
    for (int ox = -1; ox <= 1; ++ox) {
      const int nx = gx + ox;
      const int ny = gy + oy;
      if (nx < 0 || ny < 0 || nx >= static_cast<int>(map->info.width) ||
        ny >= static_cast<int>(map->info.height)) {
        continue;
      }
      const int value = map->data[static_cast<std::size_t>(ny) * map->info.width + nx];
      if (value >= 50) {
        return true;
      }
    }
  }
  return false;
}

bool OdomCalibrationWidget::loadCurrentFactor(double & factor, QString & error) const
{
  std::ifstream input(config_file_);
  if (!input.is_open()) {
    error = "无法打开配置文件";
    return false;
  }
  bool in_section = false;
  std::string line;
  while (std::getline(input, line)) {
    const auto first = line.find_first_not_of(" \t");
    if (first == std::string::npos) {
      continue;
    }
    if (line[first] == '[') {
      in_section = line.substr(first, 16).find("[odom_node_conf]") == 0;
      continue;
    }
    if (!in_section) {
      continue;
    }
    const auto key = line.find("odom_node_vx_factor");
    if (key != std::string::npos && line.find('=', key) != std::string::npos) {
      try {
        factor = std::stod(line.substr(line.find('=', key) + 1));
        return std::isfinite(factor) && factor > 0.0;
      } catch (const std::exception &) {
        break;
      }
    }
  }
  error = "配置中没有有效的 odom_node_vx_factor";
  return false;
}

bool OdomCalibrationWidget::saveFactor(const double factor, QString & error) const
{
  std::ifstream input(config_file_);
  if (!input.is_open()) {
    error = "无法打开配置文件";
    return false;
  }
  std::vector<std::string> lines;
  std::string line;
  bool in_section = false;
  bool replaced = false;
  while (std::getline(input, line)) {
    const auto first = line.find_first_not_of(" \t");
    if (first != std::string::npos && line[first] == '[') {
      in_section = line.substr(first, 16).find("[odom_node_conf]") == 0;
    }
    if (in_section) {
      const auto key = line.find("odom_node_vx_factor");
      const auto equal = line.find('=', key == std::string::npos ? 0 : key);
      if (key != std::string::npos && equal != std::string::npos) {
        const auto comment = line.find('#', equal + 1U);
        std::ostringstream value;
        value.setf(std::ios::fixed);
        value.precision(8);
        value << factor;
        line = line.substr(0, equal + 1U) + value.str() +
          (comment == std::string::npos ? std::string() : line.substr(comment));
        replaced = true;
      }
    }
    lines.push_back(line);
  }
  if (!replaced) {
    error = "配置中没有 odom_node_vx_factor";
    return false;
  }

  const std::filesystem::path target(config_file_);
  const std::filesystem::path temporary = target.string() + ".odom_calibration.tmp";
  {
    std::ofstream output(temporary, std::ios::out | std::ios::trunc);
    if (!output.is_open()) {
      error = "无法创建临时配置文件";
      return false;
    }
    for (const auto & item : lines) {
      output << item << '\n';
    }
  }
  std::error_code rename_error;
  std::filesystem::rename(temporary, target, rename_error);
  if (rename_error) {
    error = QString("替换配置文件失败: %1").arg(rename_error.message().c_str());
    std::error_code remove_error;
    std::filesystem::remove(temporary, remove_error);
    return false;
  }
  return true;
}

double OdomCalibrationWidget::yawFromQuaternion(
  const geometry_msgs::msg::Quaternion & quaternion)
{
  return std::atan2(
    2.0 * (quaternion.w * quaternion.z + quaternion.x * quaternion.y),
    1.0 - 2.0 * (quaternion.y * quaternion.y + quaternion.z * quaternion.z));
}

double OdomCalibrationWidget::median(const std::vector<double> & values)
{
  if (values.empty()) {
    return 0.0;
  }
  auto sorted = values;
  std::sort(sorted.begin(), sorted.end());
  const std::size_t middle = sorted.size() / 2U;
  return sorted.size() % 2U == 0U ?
    (sorted[middle - 1U] + sorted[middle]) * 0.5 : sorted[middle];
}

void OdomCalibrationWidget::appendLog(const QString & text)
{
  if (log_text_) {
    log_text_->append(QString("[%1] %2")
      .arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"), text));
  }
}

}  // namespace picker_studio
