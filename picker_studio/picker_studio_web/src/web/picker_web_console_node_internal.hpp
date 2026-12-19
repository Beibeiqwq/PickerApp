#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <future>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <map>
#include <mutex>
#include <numeric>
#include <optional>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <sstream>
#include <set>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#include <boost/asio.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/websocket.hpp>
#include <nlohmann/json.hpp>
#include <action_msgs/msg/goal_status_array.hpp>
#include <ament_index_cpp/get_package_share_directory.hpp>
#include <builtin_interfaces/msg/time.hpp>
#include <diagnostic_msgs/msg/diagnostic_array.hpp>
#include <geometry_msgs/msg/pose_with_covariance_stamped.hpp>
#include <geometry_msgs/msg/twist.hpp>
#include <nav_msgs/msg/occupancy_grid.hpp>
#include <nav_msgs/msg/odometry.hpp>
#include <nav_msgs/msg/path.hpp>
#include <nav2_msgs/srv/clear_entire_costmap.hpp>
#include <picker_interfaces/action/road_net_navigate.hpp>
#include <picker_interfaces/diagnostic_state.hpp>
#include <picker_interfaces/msg/task_status.hpp>
#include <rcl_interfaces/msg/log.hpp>
#include "picker_studio/service/warehouse_api.hpp"
#include "picker_studio/service/project_paths.hpp"
#include <rclcpp/rclcpp.hpp>
#include <rclcpp_action/rclcpp_action.hpp>
#include <sensor_msgs/msg/battery_state.hpp>
#include <sensor_msgs/msg/laser_scan.hpp>
#include <sensor_msgs/msg/point_cloud2.hpp>
#include <sensor_msgs/point_cloud2_iterator.hpp>
#include <slam_toolbox/srv/save_map.hpp>
#include <slam_toolbox/srv/serialize_pose_graph.hpp>
#include <std_srvs/srv/trigger.hpp>
#include <tf2/utils.h>
#include <tf2/LinearMath/Matrix3x3.h>
#include <tf2/LinearMath/Quaternion.h>
#include <tf2_ros/buffer.h>
#include <tf2_ros/buffer_interface.hpp>
#include <tf2_ros/transform_listener.h>
#include "ros_log_buffer.hpp"
#include "mapping_params_config.hpp"

namespace picker_studio::web_detail
{
using Json = nlohmann::json;
using RoadNetNavigate = picker_interfaces::action::RoadNetNavigate;
using GoalHandleRoadNetNavigate = rclcpp_action::ClientGoalHandle<RoadNetNavigate>;
using SaveMap = slam_toolbox::srv::SaveMap;
using SerializePoseGraph = slam_toolbox::srv::SerializePoseGraph;
using ClearEntireCostmap = nav2_msgs::srv::ClearEntireCostmap;
using Trigger = std_srvs::srv::Trigger;
using TaskStatus = picker_interfaces::msg::TaskStatus;
using TransformLookup = std::function<std::optional<std::array<double, 6>>(
  const std::string &, const builtin_interfaces::msg::Time &)>;

inline constexpr size_t kMaxVirtualWalls = 256U;
inline constexpr size_t kMaxVirtualWallFileBytes = 512U * 1024U;

struct WebSnapshot
{
  Json state;
  std::vector<uint8_t> map_frame;
  std::vector<uint8_t> route_map_frame;
  std::vector<uint8_t> scan_frame;
  std::vector<std::vector<uint8_t>> extra_frames;
  uint64_t map_revision{0};
  uint64_t route_map_revision{0};
  uint64_t extra_revision{0};
};

double yawFromQuaternion(const geometry_msgs::msg::Quaternion & q);
std::string workspaceRoot();
std::string loadSecret(const char * value_env, const char * file_env, const char * name);
std::string base64Encode(const std::vector<uint8_t> & data);
std::optional<std::vector<uint8_t>> base64Decode(const std::string & text);
bool validVirtualWall(const Json & wall);
bool validateVirtualWalls(const Json & walls, std::string & error);
size_t virtualWallSamples(const Json & wall);
bool hasParentPathComponent(const std::filesystem::path & path);
bool pathWithin(const std::filesystem::path & root, const std::filesystem::path & path);
std::filesystem::path canonicalPath(const std::filesystem::path & path, const char * description);
std::filesystem::path checkedMapResource(
  const std::filesystem::path & yaml_path, const std::string & resource_name,
  const std::filesystem::path & allowed_root, const char * description);
std::filesystem::path checkedMapYaml(
  const std::filesystem::path & yaml_path, const std::filesystem::path & allowed_root);
std::vector<uint8_t> mapFrame(const nav_msgs::msg::OccupancyGrid & map);
std::vector<uint8_t> editMapFrame(
  const std::filesystem::path & yaml_path, const std::filesystem::path & allowed_root,
  bool occupancy = false);
std::vector<uint8_t> staticMapFrame(
  const std::filesystem::path & yaml_path, const std::filesystem::path & allowed_root);
bool sameMap(const nav_msgs::msg::OccupancyGrid & lhs, const nav_msgs::msg::OccupancyGrid & rhs);
std::vector<uint8_t> occupancyFrame(const nav_msgs::msg::OccupancyGrid & map, uint8_t type);
Json pathJson(const std::optional<nav_msgs::msg::Path> & path);
std::vector<uint8_t> scanFrame(const sensor_msgs::msg::LaserScan & scan,
  const TransformLookup & transform_lookup);

class WebConsoleServer;

class PickerWebConsoleNode : public rclcpp::Node,
                             public std::enable_shared_from_this<PickerWebConsoleNode>
{
public:
  PickerWebConsoleNode();

  ~PickerWebConsoleNode() override;

  void startServer();
  void stopServer();

private:
  struct SystemMetrics
  {
    Json json = {
      {"cpu_percent", nullptr}, {"memory_total_bytes", nullptr},
      {"memory_used_bytes", nullptr}, {"memory_available_bytes", nullptr},
      {"memory_percent", nullptr}, {"disk_total_bytes", nullptr},
      {"disk_used_bytes", nullptr}, {"disk_available_bytes", nullptr},
      {"disk_percent", nullptr}, {"temperature_c", nullptr},
      {"temperature_source", nullptr}, {"uptime_sec", nullptr}};
    unsigned long long cpu_total = 0;
    unsigned long long cpu_idle = 0;
    bool cpu_sampled = false;
  };

  void updateSystemMetrics();

  void loadRouteNodes(const std::string & filepath);

  void loadStaticMap(const std::string & map_file);

  void refreshTaskConfigCache();

  std::string routeFileForMap(const std::string & map_file) const;

  std::filesystem::path mapDirectoryForMap(const std::string & map_file) const;

  std::filesystem::path virtualWallFileForMap(const std::string & map_file) const;

  bool safeMapSidecarPath(const std::filesystem::path & path) const;

  Json readVirtualWalls(const std::string & map_file);

  void loadVirtualWalls(const std::string & map_file);

  bool saveVirtualWallsFile(const std::string & map_file, const Json & walls);

  bool saveVirtualWallsLocked(const std::string & map_file);

  Json virtualWallsJson();

  Json staticTfSnapshot();

  Json saveStaticTf(const Json & static_tf);

  Json mappingParamsSnapshot();

  Json saveMappingParams(const Json & values);

  void clearCostmaps();

  void publishVirtualWalls();

  Json addVirtualWall(const Json & message);

  Json deleteVirtualWall(uint64_t id);

  Json clearVirtualWalls();

  Json saveRouteGraph();

  Json addRouteNode(double x, double y, const std::string & name);

  Json addRouteEdge(uint16_t start_id, uint16_t end_id);

  Json deleteRouteNode(uint16_t id);

  Json deleteRouteEdge(uint16_t id);

  Json adjustRouteClearance(
    const std::vector<uint16_t> & ids, const double left_target, const double right_target,
    const std::string & priority, const std::string & wall_source);

  WebSnapshot snapshot();

  Json handleCommand(const std::string & client, const Json & message);
  Json handleConsoleCommand(const std::string & client, const Json & message, bool remote);
  Json studioControlStatus();
  void releaseConsole(const std::string & client);
  bool remoteControlEnabled(std::chrono::steady_clock::time_point now) const;
  void expireRemoteControl();
  void releaseRemoteControl();

  Json saveMap(const std::string & requested_name);

  Json serializeMap(const std::string & requested_name);

  void sendRouteGoal(uint16_t goal_id);

  std::string selectedMapFile();

  std::string selectedPosegraphFile();

  bool mapFileWithinRoot(const std::filesystem::path & map_file) const;

  static bool posegraphExists(const std::filesystem::path & base);

  static bool validMapName(const std::string & name);

  Json loadMapEdit(const std::string & name);

  Json saveMapEditVirtualWalls(const std::string & name, const Json & walls);

  Json saveMapEdit(const std::string & name, const std::string & source,
    const std::string & pixels_b64);

  Json listMaps();

  Json selectMap(const std::string & path);

  Json renameMap(const std::string & old_name, const std::string & new_name);

  Json deleteMap(const std::string & name);

  Json routeQueueJson();

  void dispatchNextQueuedGoal();

  Json startTask(
    const std::string & mode, const std::string & requested_map,
    const std::string & requested_localization_method,
    const bool requested_auto_relocalize);

  Json startBtTask(int start_index, const std::string & start_waypoint);

  void stopBtTask(bool wait_for_exit);

  void stopTask(bool wait_for_exit);

  void monitorTask(pid_t child, int log_fd);

  void appendTaskLog(const std::string & line);

  void appendTaskLogLocked(const std::string & line);

  void releaseTeleop(const std::string & client);

  void stopTeleop();

  void publishStop();

  void checkTeleopWatchdog();

  RosLogBatch rosLogsSince(uint64_t sequence) const;

  double max_vx_{0.2};
  double max_wz_{0.45};
  std::mutex data_mutex_;
  std::optional<nav_msgs::msg::OccupancyGrid> map_;
  std::optional<sensor_msgs::msg::LaserScan> scan_;
  std::optional<nav_msgs::msg::Odometry> odom_;
  std::optional<sensor_msgs::msg::BatteryState> battery_;
  picker_diagnostics::Cache diagnostics_cache_;
  double diagnostics_timeout_sec_{3.0};
  std::optional<nav_msgs::msg::Path> planned_path_;
  std::optional<nav_msgs::msg::Path> follow_path_;
  std::optional<nav_msgs::msg::OccupancyGrid> global_costmap_;
  std::optional<nav_msgs::msg::OccupancyGrid> local_costmap_;
  std::vector<uint8_t> map_frame_cache_;
  std::vector<uint8_t> route_map_frame_cache_;
  std::vector<uint8_t> global_costmap_frame_cache_;
  std::vector<uint8_t> local_costmap_frame_cache_;
  uint64_t map_revision_{0};
  uint64_t route_map_revision_{0};
  uint64_t extra_revision_{0};
  std::string map_topic_{"/map"};
  std::string scan_topic_{"/scan_filtered"};
  std::string odom_topic_{"/picker_car/odom"};
  std::string battery_topic_{"/picker_car/battery_state"};
  std::string planned_path_topic_{"/planned_path"};
  std::string follow_path_topic_{"/follow_path"};
  std::string global_costmap_topic_{"/global_costmap/costmap_raw"};
  std::string local_costmap_topic_{"/local_costmap/costmap"};
  std::string virtual_wall_topic_{"/picker/virtual_walls"};
  std::string global_costmap_clear_service_{"/global_costmap/clear_entirely_global_costmap"};
  std::string local_costmap_clear_service_{"/local_costmap/clear_entirely_local_costmap"};
  std::string relocalize_service_{"/relocalize"};
  std::string map_save_service_{"/slam_toolbox/save_map"};
  std::string map_serialize_service_{"/slam_toolbox/serialize_map"};
  std::string map_save_directory_;
  std::string mapping_params_file_;
  std::string default_map_file_;
  std::string localization_method_{"cartographer"};
  bool auto_relocalize_{false};
  std::string selected_map_file_;
  std::string selected_posegraph_file_;
  std::mutex map_library_mutex_;
  mutable std::mutex virtual_wall_mutex_;
  std::vector<Json> virtual_walls_;
  uint64_t next_virtual_wall_id_{1};
  std::string virtual_wall_map_file_;
  std::string route_stage_;
  std::string route_message_;
  uint16_t route_next_node_{0};
  Json route_nodes_{Json::array()};
  Json route_document_{Json::object()};
  bool route_dirty_{false};
  Json route_edges_{Json::array()};
  std::mutex route_mutex_;
  std::atomic_bool route_active_{false};
  std::mutex queue_mutex_;
  std::vector<uint16_t> route_queue_;
  std::atomic_bool manual_active_{false};
  std::mutex teleop_mutex_;
  std::string manual_owner_;
  std::chrono::steady_clock::time_point manual_last_command_{};
  std::mutex task_operation_mutex_;
  std::mutex task_mutex_;
  pid_t task_pid_{-1};
  std::string task_mode_{"idle"};
  bool task_stopping_{false};
  std::chrono::steady_clock::time_point task_stop_requested_{};
  std::deque<std::string> task_logs_;
  std::thread task_reader_;
  WarehouseApi warehouse_api_;
  std::mutex config_mutex_;
  Json task_config_cache_{Json{{"tasks", Json::array()}, {"nodes", Json::array()}}};
  std::mutex bt_task_operation_mutex_;
  std::mutex bt_task_mutex_;
  pid_t bt_task_pid_{-1};
  std::thread bt_task_reader_;
  std::optional<TaskStatus> bt_task_status_;
  RosLogBuffer ros_log_buffer_;
  tf2_ros::Buffer tf_buffer_;
  tf2_ros::TransformListener tf_listener_;
  rclcpp::Subscription<nav_msgs::msg::OccupancyGrid>::SharedPtr map_sub_;
  rclcpp::Subscription<nav_msgs::msg::OccupancyGrid>::SharedPtr map_fallback_sub_;
  rclcpp::Subscription<sensor_msgs::msg::LaserScan>::SharedPtr scan_sub_;
  rclcpp::Subscription<nav_msgs::msg::Odometry>::SharedPtr odom_sub_;
  rclcpp::Subscription<sensor_msgs::msg::BatteryState>::SharedPtr battery_sub_;
  rclcpp::Subscription<diagnostic_msgs::msg::DiagnosticArray>::SharedPtr diagnostics_sub_;
  rclcpp::Subscription<nav_msgs::msg::Path>::SharedPtr planned_path_sub_;
  rclcpp::Subscription<nav_msgs::msg::Path>::SharedPtr follow_path_sub_;
  rclcpp::Subscription<nav_msgs::msg::OccupancyGrid>::SharedPtr global_costmap_sub_;
  rclcpp::Subscription<nav_msgs::msg::OccupancyGrid>::SharedPtr local_costmap_sub_;
  rclcpp::Subscription<action_msgs::msg::GoalStatusArray>::SharedPtr route_status_sub_;
  rclcpp::Subscription<RoadNetNavigate::Impl::FeedbackMessage>::SharedPtr route_feedback_sub_;
  rclcpp::Subscription<TaskStatus>::SharedPtr task_status_sub_;
  rclcpp::Subscription<rcl_interfaces::msg::Log>::SharedPtr rosout_sub_;
  rclcpp::Publisher<geometry_msgs::msg::Twist>::SharedPtr cmd_pub_;
  rclcpp::Publisher<geometry_msgs::msg::PoseWithCovarianceStamped>::SharedPtr initial_pose_pub_;
  rclcpp::Publisher<sensor_msgs::msg::PointCloud2>::SharedPtr virtual_wall_pub_;
  std::string initial_pose_topic_;
  rclcpp_action::Client<RoadNetNavigate>::SharedPtr route_client_;
  rclcpp::Client<SaveMap>::SharedPtr map_save_client_;
  rclcpp::Client<SerializePoseGraph>::SharedPtr map_serialize_client_;
  rclcpp::Client<ClearEntireCostmap>::SharedPtr global_costmap_clear_client_;
  rclcpp::Client<ClearEntireCostmap>::SharedPtr local_costmap_clear_client_;
  rclcpp::Client<Trigger>::SharedPtr relocalize_client_;
  rclcpp::TimerBase::SharedPtr watchdog_timer_;
  rclcpp::TimerBase::SharedPtr system_monitor_timer_;
  rclcpp::TimerBase::SharedPtr virtual_wall_timer_;
  std::mutex system_mutex_;
  SystemMetrics system_metrics_;
  std::shared_ptr<WebConsoleServer> server_;
  std::shared_ptr<WebConsoleServer> remote_server_;
  std::mutex console_control_mutex_;
  std::string remote_owner_;
  std::chrono::steady_clock::time_point remote_window_end_{};
  std::chrono::steady_clock::time_point remote_lease_end_{};
  bool remote_requires_local_authorization_{true};
  bool remote_motion_enabled_{false};
  std::string studio_vehicle_name_;
  std::string studio_vehicle_sn_;
};

}  // namespace picker_studio::web_detail
