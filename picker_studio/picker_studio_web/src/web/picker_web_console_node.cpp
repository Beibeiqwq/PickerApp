#include "picker_web_console_node_internal.hpp"
#include "picker_web_console_server.hpp"
#include "navigation_launch.hpp"

namespace picker_studio::web_detail
{

PickerWebConsoleNode::PickerWebConsoleNode()
  : Node("picker_web_console"), warehouse_api_(workspaceRoot()),
  tf_buffer_(get_clock()), tf_listener_(tf_buffer_)
{
  const auto bind_address = declare_parameter<std::string>("web_bind_address", "127.0.0.1");
  const auto port_value = declare_parameter<int>("web_port", 8081);
  const auto remote_port = declare_parameter<int>("remote_web_port", 0);
  remote_requires_local_authorization_ =
    declare_parameter<bool>("remote_requires_local_authorization", true);
  remote_motion_enabled_ = declare_parameter<bool>("remote_motion_enabled", false);
  const auto vehicle_name = std::getenv("PICKER_STUDIO_VEHICLE_NAME");
  const auto vehicle_sn = std::getenv("PICKER_STUDIO_VEHICLE_SN");
  studio_vehicle_name_ = declare_parameter<std::string>("studio_vehicle_name", vehicle_name ? vehicle_name : "");
  studio_vehicle_sn_ = declare_parameter<std::string>("studio_vehicle_sn", vehicle_sn ? vehicle_sn : "");
  const auto token = loadSecret("PICKER_WEB_TOKEN", "PICKER_WEB_TOKEN_FILE", "web_token");
  const auto index_path = declare_parameter<std::string>("web_index_path", "");
  diagnostics_timeout_sec_ = std::max(
    0.1, declare_parameter<double>("diagnostics.source_timeout_sec", 3.0));
  map_topic_ = declare_parameter<std::string>("topics.map", "/map");
  scan_topic_ = declare_parameter<std::string>("topics.scan", "/scan_filtered");
  odom_topic_ = declare_parameter<std::string>("topics.odom", "/picker_car/odom");
  battery_topic_ = declare_parameter<std::string>(
    "topics.battery", "/picker_car/battery_state");
  planned_path_topic_ = declare_parameter<std::string>("topics.planned_path", "/planned_path");
  follow_path_topic_ = declare_parameter<std::string>("topics.follow_path", "/follow_path");
  global_costmap_topic_ = declare_parameter<std::string>(
    "topics.global_costmap", "/global_costmap/costmap_raw");
  local_costmap_topic_ = declare_parameter<std::string>(
    "topics.local_costmap", "/local_costmap/costmap");
  virtual_wall_topic_ = declare_parameter<std::string>(
    "topics.virtual_walls", "/picker/virtual_walls");
  global_costmap_clear_service_ = declare_parameter<std::string>(
    "costmap.clear_global_service", "/global_costmap/clear_entirely_global_costmap");
  local_costmap_clear_service_ = declare_parameter<std::string>(
    "costmap.clear_local_service", "/local_costmap/clear_entirely_local_costmap");
  relocalize_service_ = declare_parameter<std::string>(
    "navigation.relocalize_service", "/relocalize");
  initial_pose_topic_ = declare_parameter<std::string>(
    "topics.initial_pose", "/initialpose");
  map_save_service_ = declare_parameter<std::string>(
    "mapping.map_save_service", "/slam_toolbox/save_map");
  map_save_directory_ = declare_parameter<std::string>(
    "mapping.map_save_directory", ProjectPaths::mapsRoot().string());
  // 地图和路网使用同目录、同文件名，便于一起编辑和管理。
  default_map_file_ = declare_parameter<std::string>(
    "navigation.default_map_file", ProjectPaths::defaultMapFile().string());
  localization_method_ = declare_parameter<std::string>(
    "navigation.localization_method", "cartographer");
  if (!isSupportedLocalizationMethod(localization_method_)) {
    throw std::invalid_argument("navigation.localization_method 无效: " + localization_method_);
  }
  auto_relocalize_ = declare_parameter<bool>(
    "navigation.auto_relocalize", true) && localization_method_ == "amcl";
  map_serialize_service_ = declare_parameter<std::string>(
    "mapping.map_serialize_service", "/slam_toolbox/serialize_map");
  mapping_params_file_ = declare_parameter<std::string>(
    "mapping.params_file",
    (ProjectPaths::configRoot() / "localization/mapper_params_online_async.yaml").string());
  max_vx_ = declare_parameter<double>("teleop.max_linear_speed", 0.20);
  max_wz_ = declare_parameter<double>("teleop.max_angular_speed", 0.45);
  if (port_value < 1 || port_value > 65535) {
    throw std::invalid_argument("web_port 必须在 1~65535 之间");
  }
  if (remote_port < 0 || remote_port > 65535 || remote_port == port_value) {
    throw std::invalid_argument("remote_web_port 无效或与 web_port 冲突");
  }
  if (max_vx_ <= 0.0 || max_vx_ > 0.5 || max_wz_ <= 0.0 || max_wz_ > 1.0) {
    throw std::invalid_argument("遥控速度范围必须满足 0 < vx <= 0.5, 0 < wz <= 1.0");
  }
  const auto package_share = ament_index_cpp::get_package_share_directory("picker_studio_web");
  const auto page = index_path.empty() ? package_share + "/web/index.html" : index_path;
  if (!std::filesystem::is_regular_file(default_map_file_)) {
    const auto available = listMaps();
    if (!available["maps"].empty()) default_map_file_ = available["maps"][0].value("path", "");
  }
  loadRouteNodes(routeFileForMap(default_map_file_));
  loadStaticMap(default_map_file_);
  loadVirtualWalls(default_map_file_);
  refreshTaskConfigCache();

  const auto map_callback = [this](nav_msgs::msg::OccupancyGrid::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      // The reliable and best-effort compatibility subscriptions can both receive
      // the same reliable publisher. Avoid encoding and broadcasting duplicate maps.
      if (map_ && sameMap(*map_, *msg)) return;
      map_ = *msg;
      map_frame_cache_ = mapFrame(*msg);
      ++map_revision_;
    };
  map_sub_ = create_subscription<nav_msgs::msg::OccupancyGrid>(
    map_topic_, rclcpp::QoS(rclcpp::KeepLast(1)).reliable().transient_local(), map_callback);
  // 兼容部分建图节点发布的 volatile / best-effort OccupancyGrid。
  map_fallback_sub_ = create_subscription<nav_msgs::msg::OccupancyGrid>(
    map_topic_, rclcpp::QoS(rclcpp::KeepLast(1)).best_effort(), map_callback);
  scan_sub_ = create_subscription<sensor_msgs::msg::LaserScan>(
    scan_topic_, rclcpp::SensorDataQoS(),
    [this](sensor_msgs::msg::LaserScan::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      scan_ = *msg;
    });
  odom_sub_ = create_subscription<nav_msgs::msg::Odometry>(
    odom_topic_, rclcpp::QoS(10),
    [this](nav_msgs::msg::Odometry::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      odom_ = *msg;
    });
  battery_sub_ = create_subscription<sensor_msgs::msg::BatteryState>(
    battery_topic_, rclcpp::QoS(10),
    [this](sensor_msgs::msg::BatteryState::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      battery_ = *msg;
    });
  diagnostics_sub_ = create_subscription<diagnostic_msgs::msg::DiagnosticArray>(
    "/diagnostics", rclcpp::QoS(100).best_effort(),
    [this](diagnostic_msgs::msg::DiagnosticArray::ConstSharedPtr msg) {
      if (!msg) return;
      diagnostics_cache_.update(*msg);
    });
  planned_path_sub_ = create_subscription<nav_msgs::msg::Path>(
    planned_path_topic_, rclcpp::QoS(1).transient_local().reliable(),
    [this](nav_msgs::msg::Path::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      planned_path_ = *msg;
    });
  follow_path_sub_ = create_subscription<nav_msgs::msg::Path>(
    follow_path_topic_, rclcpp::QoS(1).transient_local().reliable(),
    [this](nav_msgs::msg::Path::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      follow_path_ = *msg;
    });
  global_costmap_sub_ = create_subscription<nav_msgs::msg::OccupancyGrid>(
    global_costmap_topic_, rclcpp::QoS(1).best_effort(),
    [this](nav_msgs::msg::OccupancyGrid::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      global_costmap_ = *msg;
      global_costmap_frame_cache_ = occupancyFrame(*msg, 3);
      ++extra_revision_;
    });
  local_costmap_sub_ = create_subscription<nav_msgs::msg::OccupancyGrid>(
    local_costmap_topic_, rclcpp::QoS(1).best_effort(),
    [this](nav_msgs::msg::OccupancyGrid::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      local_costmap_ = *msg;
      local_costmap_frame_cache_ = occupancyFrame(*msg, 4);
      ++extra_revision_;
    });
  route_status_sub_ = create_subscription<action_msgs::msg::GoalStatusArray>(
    "/road_net_navigate/_action/status", rclcpp::SystemDefaultsQoS(),
    [this](action_msgs::msg::GoalStatusArray::ConstSharedPtr msg) {
      bool active = false;
      for (const auto & status : msg->status_list) {
        if (status.status == action_msgs::msg::GoalStatus::STATUS_ACCEPTED ||
          status.status == action_msgs::msg::GoalStatus::STATUS_EXECUTING ||
          status.status == action_msgs::msg::GoalStatus::STATUS_CANCELING)
        {
          active = true;
          break;
        }
      }
      const bool was_active = route_active_.exchange(active);
      if (was_active && !active) dispatchNextQueuedGoal();
    });
  route_feedback_sub_ = create_subscription<RoadNetNavigate::Impl::FeedbackMessage>(
    "/road_net_navigate/_action/feedback", rclcpp::SystemDefaultsQoS(),
    [this](RoadNetNavigate::Impl::FeedbackMessage::ConstSharedPtr msg) {
      const auto & feedback = msg->feedback;
      std::lock_guard<std::mutex> lock(data_mutex_);
      route_stage_ = feedback.stage;
      route_message_ = feedback.message;
      route_next_node_ = feedback.next_node_id;
    });
  task_status_sub_ = create_subscription<TaskStatus>(
    "/picker_bt_main/task_status", rclcpp::QoS(10).reliable(),
    [this](TaskStatus::ConstSharedPtr msg) {
      std::lock_guard<std::mutex> lock(data_mutex_);
      bt_task_status_ = *msg;
    });
  rosout_sub_ = create_subscription<rcl_interfaces::msg::Log>(
    "/rosout", rclcpp::RosoutQoS(),
    [this](rcl_interfaces::msg::Log::ConstSharedPtr msg) {
      ros_log_buffer_.append(*msg);
    });
  cmd_pub_ = create_publisher<geometry_msgs::msg::Twist>(
    "/cmd_vel", rclcpp::QoS(1).reliable());
  initial_pose_pub_ = create_publisher<geometry_msgs::msg::PoseWithCovarianceStamped>(
    initial_pose_topic_, rclcpp::QoS(10).reliable());
  virtual_wall_pub_ = create_publisher<sensor_msgs::msg::PointCloud2>(
    virtual_wall_topic_, rclcpp::QoS(1).reliable().transient_local());
  global_costmap_clear_client_ = create_client<ClearEntireCostmap>(global_costmap_clear_service_);
  local_costmap_clear_client_ = create_client<ClearEntireCostmap>(local_costmap_clear_service_);
  relocalize_client_ = create_client<Trigger>(relocalize_service_);
  virtual_wall_timer_ = create_wall_timer(
    std::chrono::milliseconds(500), std::bind(&PickerWebConsoleNode::publishVirtualWalls, this));
  route_client_ = rclcpp_action::create_client<RoadNetNavigate>(this, "road_net_navigate");
  map_save_client_ = create_client<SaveMap>(map_save_service_);
  map_serialize_client_ = create_client<SerializePoseGraph>(map_serialize_service_);
  watchdog_timer_ = create_wall_timer(
    std::chrono::milliseconds(100), [this]() {
      checkTeleopWatchdog();
      std::unique_lock<std::mutex> lock(console_control_mutex_, std::try_to_lock);
      if (lock.owns_lock()) expireRemoteControl();
    });
  updateSystemMetrics();
  system_monitor_timer_ = create_wall_timer(
    std::chrono::seconds(1), std::bind(&PickerWebConsoleNode::updateSystemMetrics, this));

  server_ = createWebConsoleServer(
    bind_address, static_cast<uint16_t>(port_value), token, page,
    [this]() { return snapshot(); },
    [this](uint64_t sequence) { return rosLogsSince(sequence); },
    [this](const std::string & client, const Json & message) {
      return handleConsoleCommand(client, message, false);
    },
    [this](const std::string & client) { releaseConsole(client); });
  if (remote_port != 0) {
    try {
      const auto remote_token = loadSecret(
        "PICKER_STUDIO_REMOTE_TOKEN", "PICKER_STUDIO_REMOTE_TOKEN_FILE", "studio_remote_token");
      if (remote_token.size() < 32 || remote_token == token) {
        throw std::invalid_argument("远程控制台需要独立且至少 32 字符的令牌");
      }
      remote_server_ = createWebConsoleServer(
        "127.0.0.1", static_cast<uint16_t>(remote_port), remote_token, page,
        [this]() { return snapshot(); },
        [this](uint64_t sequence) { return rosLogsSince(sequence); },
        [this](const std::string & client, const Json & message) {
          return handleConsoleCommand(client, message, true);
        },
        [this](const std::string & client) { releaseConsole(client); });
      RCLCPP_INFO(get_logger(), "Remote Studio listening on 127.0.0.1:%d", static_cast<int>(remote_port));
    } catch (const std::exception & error) {
      RCLCPP_ERROR(get_logger(), "Remote Studio disabled: %s", error.what());
    }
  }
  RCLCPP_INFO(get_logger(), "Web console page: %s", page.c_str());
  RCLCPP_INFO(get_logger(), "Web console listening on %s:%d",
    bind_address.c_str(), static_cast<int>(port_value));
  }

PickerWebConsoleNode::~PickerWebConsoleNode()
{
  stopServer();
  stopTask(true);
  stopBtTask(true);
  }

RosLogBatch PickerWebConsoleNode::rosLogsSince(uint64_t sequence) const
{
  return ros_log_buffer_.since(sequence);
}

void PickerWebConsoleNode::startServer()
{
  server_->start();
  if (remote_server_) remote_server_->start();
}

void PickerWebConsoleNode::stopServer()
{
  if (remote_server_) remote_server_->stop();
  if (server_) server_->stop();
  stopTeleop();
  }

void PickerWebConsoleNode::updateSystemMetrics()
{
  SystemMetrics next;
  bool cpu_read = false;
  {
    std::ifstream file("/proc/stat");
    std::string label;
    unsigned long long user = 0, nice = 0, system = 0, idle = 0, iowait = 0;
    unsigned long long irq = 0, softirq = 0, steal = 0;
    if (file >> label >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal &&
      label == "cpu")
    {
      cpu_read = true;
      const auto total = user + nice + system + idle + iowait + irq + softirq + steal;
      const auto idle_all = idle + iowait;
      std::lock_guard<std::mutex> lock(system_mutex_);
      if (system_metrics_.cpu_sampled && total > system_metrics_.cpu_total) {
        const auto total_delta = total - system_metrics_.cpu_total;
        const auto idle_delta = idle_all >= system_metrics_.cpu_idle ?
          idle_all - system_metrics_.cpu_idle : 0;
        next.json["cpu_percent"] = std::max(0.0, std::min(100.0,
          100.0 * static_cast<double>(total_delta - std::min(total_delta, idle_delta)) /
          static_cast<double>(total_delta)));
      }
      next.cpu_total = total;
      next.cpu_idle = idle_all;
      next.cpu_sampled = true;
    }
  }
  next.json["cpu_cores"] = static_cast<unsigned int>(std::max(1L, sysconf(_SC_NPROCESSORS_ONLN)));
  {
    std::ifstream file("/proc/meminfo");
    std::string line;
    unsigned long long total = 0, available = 0;
    while (std::getline(file, line)) {
      std::istringstream row(line);
      std::string key;
      unsigned long long value = 0;
      if (!(row >> key >> value)) continue;
      if (key == "MemTotal:") total = value * 1024ULL;
      else if (key == "MemAvailable:") available = value * 1024ULL;
    }
    if (total > 0) {
      const auto used = total > available ? total - available : 0;
      next.json["memory_total_bytes"] = total;
      next.json["memory_available_bytes"] = available;
      next.json["memory_used_bytes"] = used;
      next.json["memory_percent"] = 100.0 * static_cast<double>(used) /
        static_cast<double>(total);
    }
  }
  {
    struct statvfs stats {};
    if (statvfs("/", &stats) == 0) {
      const auto total = static_cast<unsigned long long>(stats.f_blocks) * stats.f_frsize;
      const auto available = static_cast<unsigned long long>(stats.f_bavail) * stats.f_frsize;
      const auto used = total > available ? total - available : 0;
      next.json["disk_total_bytes"] = total;
      next.json["disk_available_bytes"] = available;
      next.json["disk_used_bytes"] = used;
      if (total > 0) next.json["disk_percent"] = 100.0 * static_cast<double>(used) /
        static_cast<double>(total);
    }
  }
  {
    std::ifstream file("/proc/uptime");
    double uptime = 0.0;
    if (file >> uptime && std::isfinite(uptime) && uptime >= 0.0) {
      next.json["uptime_sec"] = uptime;
    }
  }
  try {
    int best_score = -1;
    double best_temp = 0.0;
    std::string best_source;
    for (const auto & entry : std::filesystem::directory_iterator("/sys/class/thermal")) {
      if (!entry.is_directory() || entry.path().filename().string().rfind("thermal_zone", 0) != 0) continue;
      std::string type;
      std::ifstream type_file(entry.path() / "type");
      std::getline(type_file, type);
      std::string lower = type;
      std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      int score = lower.find("cpu") != std::string::npos ? 3 :
        (lower.find("soc") != std::string::npos ? 2 :
        (lower.find("thermal") != std::string::npos ? 1 : 0));
      std::ifstream temp_file(entry.path() / "temp");
      double raw = 0.0;
      if (score > 0 && temp_file >> raw && std::isfinite(raw)) {
        if (raw > 1000.0) raw /= 1000.0;
        if (score > best_score) { best_score = score; best_temp = raw; best_source = type; }
      }
    }
    if (best_score >= 0) {
      next.json["temperature_c"] = best_temp;
      next.json["temperature_source"] = best_source.empty() ? "thermal" : best_source;
    }
  } catch (const std::exception &) {
  }
  {
    std::lock_guard<std::mutex> lock(system_mutex_);
    if (cpu_read) {
      next.cpu_sampled = true;
      system_metrics_.cpu_total = next.cpu_total;
      system_metrics_.cpu_idle = next.cpu_idle;
      system_metrics_.cpu_sampled = next.cpu_sampled;
    }
    if (!next.json["cpu_percent"].is_null()) {
      system_metrics_.json["cpu_percent"] = next.json["cpu_percent"];
    } else if (!cpu_read) system_metrics_.json["cpu_percent"] = nullptr;
    for (const auto & key : {"memory_total_bytes", "memory_used_bytes", "memory_available_bytes",
      "memory_percent", "disk_total_bytes", "disk_used_bytes", "disk_available_bytes",
      "disk_percent", "temperature_c", "temperature_source", "uptime_sec"}) {
      system_metrics_.json[key] = next.json[key];
    }
    system_metrics_.json["cpu_cores"] = next.json["cpu_cores"];
  }
  }

}  // namespace picker_studio::web_detail
