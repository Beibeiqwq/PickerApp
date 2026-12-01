#pragma once

#include <memory>
#include <string>
#include <vector>

#include <QString>
#include <QWidget>

#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/string.hpp>
#include <tf2_ros/buffer.h>
#include <tf2_ros/create_timer_ros.h>
#include <tf2_ros/transform_listener.h>

#include "picker_studio/codec/route_graph_geojson_codec.hpp"
#include "picker_studio/model/route_graph_model.hpp"
#include "picker_studio/ui/ros_adapter.hpp"

class QLabel;
class QComboBox;
class QLineEdit;
class QSpinBox;
class QTableWidget;

namespace picker_studio
{

class RfidRoutePointDebugWidget : public QWidget
{
public:
  explicit RfidRoutePointDebugWidget(
    QWidget * parent = nullptr, std::shared_ptr<RosAdapter> ros_adapter = nullptr);
  ~RfidRoutePointDebugWidget() override;

private:
  struct PendingRoutePoint
  {
    QString rfid;
    QString side;
    double x{0.0};
    double y{0.0};
    int edge_id{-1};
    QString direction{"auto"};
    int passageway{0};
    int count{0};
  };

  void buildUi();
  void chooseRoadnetFile();
  void chooseRfidRecoveryFile();
  bool loadRoadnetFile();
  bool saveRoadnetFile(bool show_message);
  bool ensureRoadnetLoaded();
  void subscribeRfidTopic();
  void resetRfidCount();
  void handleRfidMessage(const QString & raw);
  bool lookupCurrentPosition(double & x, double & y, QString & error) const;
  void addPendingRoutePoint(const QString & rfid);
  bool addRoutePoint(const PendingRoutePoint & point);
  QString currentRfidSide() const;
  QString routeNodeNameForRfid(const QString & rfid) const;
  void clearPairedRoutePointDisplay();
  bool showExistingRoutePointIfAdded(const QString & rfid);
  bool findExistingRoutePointForRfid(
    const QString & rfid,
    int & row,
    QString & side,
    QString & source) const;
  bool loadExistingRfidPose(const QString & rfid, double & x, double & y, QString & side) const;
  int nearestRouteNodeRow(double x, double y) const;
  void approvePendingRoutePoints();
  void ignorePendingRoutePoints();
  std::vector<int> selectedPendingRows() const;
  void removePendingRows(std::vector<int> rows);
  bool saveRfidRecoveryPose(const PendingRoutePoint & point, bool update_status);
  bool saveRfidRecoveryPose(
    const QString & rfid,
    const QString & side,
    double x,
    double y,
    int edge_id,
    const QString & direction,
    int passageway,
    bool update_status);
  void refreshPendingTable();
  void refreshNodeTable();

  RouteGraphModel graph_;
  RouteGraphGeoJsonCodec codec_;

  QLineEdit * roadnet_file_edit_{nullptr};
  QLineEdit * rfid_recovery_file_edit_{nullptr};
  QLineEdit * rfid_topic_edit_{nullptr};
  QLineEdit * map_frame_edit_{nullptr};
  QLineEdit * base_frame_edit_{nullptr};
  QComboBox * direction_combo_{nullptr};
  QSpinBox * current_passageway_spin_{nullptr};
  QSpinBox * threshold_spin_{nullptr};
  QLabel * status_label_{nullptr};
  QLabel * current_rfid_label_{nullptr};
  QLabel * current_count_label_{nullptr};
  QLabel * paired_route_point_label_{nullptr};
  QTableWidget * pending_table_{nullptr};
  QTableWidget * node_table_{nullptr};

  QString last_rfid_;
  QString prompted_rfid_;
  QString loaded_roadnet_file_;
  std::vector<PendingRoutePoint> pending_points_;
  int rfid_count_{0};

  rclcpp::Node::SharedPtr node_;
  std::shared_ptr<RosAdapter> ros_adapter_;
  std::unique_ptr<tf2_ros::Buffer> tf_buffer_;
  std::shared_ptr<tf2_ros::CreateTimerROS> tf_timer_interface_;
  std::unique_ptr<tf2_ros::TransformListener> tf_listener_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr rfid_subscription_;
};

}  // namespace picker_studio
