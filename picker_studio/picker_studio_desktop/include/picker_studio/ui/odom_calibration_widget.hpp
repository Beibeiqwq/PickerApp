#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <QWidget>
#include <QString>

#include <geometry_msgs/msg/transform_stamped.hpp>
#include <nav_msgs/msg/occupancy_grid.hpp>
#include <nav_msgs/msg/odometry.hpp>
#include <geometry_msgs/msg/quaternion.hpp>
#include <rclcpp/rclcpp.hpp>
#include <rcl_interfaces/srv/get_parameters.hpp>
#include <sensor_msgs/msg/laser_scan.hpp>
#include <slam_toolbox/srv/pause.hpp>
#if __has_include(<slam_toolbox/srv/clear_map.hpp>)
#include <slam_toolbox/srv/clear_map.hpp>
#define PICKER_STUDIO_HAS_CLEAR_MAP 1
#else
#define PICKER_STUDIO_HAS_CLEAR_MAP 0
#endif
#include <picker_interfaces/msg/drive_wheel_feedback.hpp>
#include <tf2_ros/buffer.h>
#include <tf2_ros/transform_listener.h>

#include "picker_studio/ui/ros_adapter.hpp"

class QLabel;
class QPushButton;
class QTextEdit;

namespace picker_studio
{

class OdomCalibrationWidget : public QWidget
{
public:
  explicit OdomCalibrationWidget(
    QWidget * parent = nullptr, std::shared_ptr<RosAdapter> ros_adapter = nullptr);
  ~OdomCalibrationWidget() override;

private:
  struct Pose2D
  {
    double x{0.0};
    double y{0.0};
    double yaw{0.0};
  };

  struct ScanSample
  {
    Pose2D odom;
    double correction{0.0};
    double score{0.0};
    std::int64_t stamp_ns{0};
  };

  void buildUi();
  void setupRos();
  void startCapture();
  void finishCapture();
  void applyFactor();
  void refreshMappingState(std::optional<bool> requested_pause = std::nullopt);
  void setMappingPaused(bool paused);
  void clearCurrentMap();
  void setMappingControlsEnabled(bool enabled);
  void setStatus(const QString & text);
  void appendLog(const QString & text);

  bool estimateCorrection(
    const sensor_msgs::msg::LaserScan & scan,
    const geometry_msgs::msg::TransformStamped & laser_transform,
    const geometry_msgs::msg::TransformStamped & base_transform,
    double & correction,
    double & score) const;
  bool isOccupied(double x, double y) const;
  bool loadCurrentFactor(double & factor, QString & error) const;
  bool saveFactor(double factor, QString & error) const;
  static double yawFromQuaternion(const geometry_msgs::msg::Quaternion & quaternion);
  static double median(const std::vector<double> & values);

  QLabel * map_state_label_{nullptr};
  QLabel * scan_state_label_{nullptr};
  QLabel * odom_state_label_{nullptr};
  QLabel * capture_state_label_{nullptr};
  QLabel * current_factor_label_{nullptr};
  QLabel * result_label_{nullptr};
  QLabel * confidence_label_{nullptr};
  QLabel * status_label_{nullptr};
  QLabel * mapping_state_label_{nullptr};
  QLabel * chassis_feedback_label_{nullptr};
  QLabel * feedback_time_label_{nullptr};
  QTextEdit * log_text_{nullptr};
  QPushButton * start_button_{nullptr};
  QPushButton * finish_button_{nullptr};
  QPushButton * apply_button_{nullptr};
  QPushButton * pause_mapping_button_{nullptr};
  QPushButton * start_mapping_button_{nullptr};
  QPushButton * clear_map_button_{nullptr};

  rclcpp::Node::SharedPtr node_;
  std::shared_ptr<RosAdapter> ros_adapter_;
  std::unique_ptr<tf2_ros::Buffer> tf_buffer_;
  std::unique_ptr<tf2_ros::TransformListener> tf_listener_;
  rclcpp::Subscription<nav_msgs::msg::OccupancyGrid>::SharedPtr map_sub_;
  rclcpp::Subscription<sensor_msgs::msg::LaserScan>::SharedPtr scan_sub_;
  rclcpp::Subscription<nav_msgs::msg::Odometry>::SharedPtr odom_sub_;
  rclcpp::Subscription<picker_interfaces::msg::DriveWheelFeedback>::SharedPtr wheel_feedback_sub_;
  rclcpp::Client<slam_toolbox::srv::Pause>::SharedPtr pause_mapping_client_;
#if PICKER_STUDIO_HAS_CLEAR_MAP
  rclcpp::Client<slam_toolbox::srv::ClearMap>::SharedPtr clear_map_client_;
#endif
  rclcpp::Client<rcl_interfaces::srv::GetParameters>::SharedPtr get_mapping_state_client_;

  mutable std::mutex data_mutex_;
  nav_msgs::msg::OccupancyGrid::ConstSharedPtr map_;
  nav_msgs::msg::Odometry::ConstSharedPtr latest_odom_;
  std::vector<ScanSample> samples_;
  std::atomic_bool capturing_{false};
  std::atomic_int scan_count_{0};
  std::atomic_int matched_count_{0};
  double current_factor_{1.0};
  double suggested_factor_{0.0};
  double displacement_m_{0.0};
  double correction_m_{0.0};
  double confidence_{0.0};
  std::string config_file_;
  std::string map_topic_;
  std::string scan_topic_;
  std::string odom_topic_;
  std::string map_frame_;
  std::string base_frame_;
  double search_range_m_{0.5};
  double score_threshold_{0.25};
  int max_scan_points_{180};
  bool mapping_paused_{false};
  bool mapping_state_known_{false};
  bool clear_map_supported_{false};
  bool mapping_query_pending_{false};
  bool mapping_control_pending_{false};
};

}  // namespace picker_studio
