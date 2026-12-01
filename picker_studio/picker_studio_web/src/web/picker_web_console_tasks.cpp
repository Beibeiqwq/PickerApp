#include "picker_web_console_node_internal.hpp"

namespace picker_studio::web_detail
{

void PickerWebConsoleNode::refreshTaskConfigCache()
{
  const auto tasks = warehouse_api_.handle("GET", "/api/v1/tasks", "");
  const auto roadnet = warehouse_api_.handle("GET", "/api/v1/roadnet", "");
  Json cached = {
    {"tasks", tasks.body.value("data", Json::object()).value("tasks", Json::array())},
    {"nodes", roadnet.body.value("data", Json::object()).value("nodes", Json::array())}};
  std::lock_guard<std::mutex> lock(config_mutex_);
  task_config_cache_ = std::move(cached);
  }

Json PickerWebConsoleNode::startTask(
  const std::string & mode, const std::string & requested_map,
  const std::string & requested_localization_method,
  const bool requested_auto_relocalize)
{
  if (mode != "mapping" && mode != "navigation") {
    return {{"t", "result"}, {"ok", false}, {"message", "不支持的任务类型"}};
  }
  // 动作服务进程被外部停止时，ActionStatus 不一定会再发送终态消息，
  // route_active_ 可能残留为 true。服务已不存在时可以安全清理这个缓存状态。
  const bool route_server_ready = route_client_->action_server_is_ready();
  if (!route_server_ready) route_active_.store(false);
  if (route_active_.load()) {
    return {{"t", "result"}, {"ok", false}, {"message", "路网导航仍在运行"}};
  }
  if (mode == "navigation" && route_server_ready) {
    return {{"t", "result"}, {"ok", false}, {"message", "路网导航服务已存在，拒绝重复启动"}};
  }
  if (mode == "mapping" && count_publishers(map_topic_) > 0) {
    return {{"t", "result"}, {"ok", false}, {"message", map_topic_ + " 已有发布者，拒绝重复启动建图"}};
  }
  std::string map_file = default_map_file_;
  std::string posegraph_file;
  std::string localization_method = requested_localization_method;
  const bool auto_relocalize = requested_auto_relocalize && localization_method == "amcl";
  RCLCPP_INFO(get_logger(), "启动导航参数: localization_method=%s, auto_relocalize=%s",
    localization_method.c_str(), auto_relocalize ? "true" : "false");
  if (mode == "navigation") {
    if (localization_method != "slam_toolbox" && localization_method != "amcl") {
      return {{"t", "result"}, {"ok", false}, {"message", "定位方式无效"}};
    }
    map_file = requested_map.empty() ? selectedMapFile() : requested_map;
    if (!std::filesystem::is_regular_file(routeFileForMap(map_file))) {
      return {{"t", "result"}, {"ok", false},
        {"message", "这张地图没有配套路网，请在路网页面编辑并保存"}};
    }
    const auto available = listMaps();
    const auto found = std::find_if(available["maps"].begin(), available["maps"].end(),
      [&map_file](const Json & map) {return map.value("path", "") == map_file;});
    if (found == available["maps"].end()) {
      return {{"t", "result"}, {"ok", false}, {"message", "请选择一张有效地图后再启动导航"}};
    }
    {
      std::lock_guard<std::mutex> lock(map_library_mutex_);
      selected_map_file_ = map_file;
      posegraph_file = found->value("posegraph", "");
      selected_posegraph_file_ = posegraph_file;
      localization_method_ = localization_method;
      auto_relocalize_ = auto_relocalize;
    }
    RCLCPP_INFO(get_logger(), "启动导航地图: map_file=%s, slam_posegraph_file=%s",
      map_file.c_str(), posegraph_file.empty() ? "<none>" : posegraph_file.c_str());
    if (localization_method == "slam_toolbox" &&
      (posegraph_file.empty() || !posegraphExists(posegraph_file))) {
      return {{"t", "result"}, {"ok", false},
        {"message", "这张地图没有配套的 SLAM 序列化文件，请选择 AMCL 或先配对位姿图"}};
    }
  }

  std::lock_guard<std::mutex> operation_lock(task_operation_mutex_);
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    if (task_pid_ > 0) {
      return {{"t", "result"}, {"ok", false}, {"message", "已有受管任务运行"}};
    }
  }
  if (task_reader_.joinable()) task_reader_.join();
  std::lock_guard<std::mutex> lock(task_mutex_);
  int pipes[2];
  if (pipe(pipes) != 0) {
    return {{"t", "result"}, {"ok", false}, {"message", "无法创建任务日志管道"}};
  }
  const pid_t child = fork();
  if (child < 0) {
    close(pipes[0]);
    close(pipes[1]);
    return {{"t", "result"}, {"ok", false}, {"message", "无法创建任务进程"}};
  }
  if (child == 0) {
    setpgid(0, 0);
    dup2(pipes[1], STDOUT_FILENO);
    dup2(pipes[1], STDERR_FILENO);
    close(pipes[0]);
    close(pipes[1]);
    if (chdir(workspaceRoot().c_str()) != 0) _exit(126);
    const char * launch_file = mode == "mapping" ?
      "picker_map_create_launch.py" : "picker_car_roadnet.launch.py";
    if (mode == "navigation") {
      std::vector<std::string> launch_args = {
        "ros2", "launch", "picker_launch", launch_file,
        "map_file:=" + map_file,
        "web_map_file:=" + map_file,
        "web_roadnet_file:=" + routeFileForMap(map_file),
        "localization_method:=" + localization_method,
        "use_auto_relocalize:=" + std::string(auto_relocalize ? "true" : "false")};
      if (!posegraph_file.empty()) {
        launch_args.push_back("slam_posegraph_file:=" + posegraph_file);
      }
      std::vector<char *> argv;
      argv.reserve(launch_args.size() + 1U);
      for (auto & arg : launch_args) argv.push_back(arg.data());
      argv.push_back(nullptr);
      execvp(argv.front(), argv.data());
    } else {
      execlp("ros2", "ros2", "launch", "picker_launch", launch_file,
        static_cast<char *>(nullptr));
    }
    _exit(127);
  }
  close(pipes[1]);
  setpgid(child, child);
  task_pid_ = child;
  task_mode_ = mode;
  task_stopping_ = false;
  task_logs_.clear();
  task_logs_.push_back(mode == "mapping" ? "启动在线建图" : "启动整车路网导航");
  task_reader_ = std::thread([this, child, fd = pipes[0]]() { monitorTask(child, fd); });
  return {{"t", "result"}, {"ok", true}, {"message", "任务已启动，进程 " + std::to_string(child)}};
  }

Json PickerWebConsoleNode::startBtTask(int start_index, const std::string & start_waypoint)
{
  std::lock_guard<std::mutex> operation_lock(bt_task_operation_mutex_);
  {
    std::lock_guard<std::mutex> lock(bt_task_mutex_);
    if (bt_task_pid_ > 0) return {{"t", "result"}, {"ok", false}, {"message", "BT 已在运行"}};
  }
  if (bt_task_reader_.joinable()) bt_task_reader_.join();
  const pid_t child = fork();
  if (child < 0) return {{"t", "result"}, {"ok", false}, {"message", "无法创建 BT 进程"}};
  if (child == 0) {
    setpgid(0, 0);
    if (chdir(workspaceRoot().c_str()) != 0) _exit(126);
    const auto task_file = ProjectPaths::btTaskFile().string();
    const auto index_arg = "start_wp_index:=" + std::to_string(start_index);
    const auto waypoint_arg = "start_waypoint:=" + start_waypoint;
    execlp("ros2", "ros2", "launch", "picker_bt_main", "picker_bt_main.launch.py",
      "interactive_start_selection:=false", index_arg.c_str(), waypoint_arg.c_str(),
      ("task_yaml_file:=" + task_file).c_str(), static_cast<char *>(nullptr));
    _exit(127);
  }
  setpgid(child, child);
  {
    std::lock_guard<std::mutex> lock(bt_task_mutex_);
    bt_task_pid_ = child;
  }
  bt_task_reader_ = std::thread([this, child]() {
    int status = 0;
    waitpid(child, &status, 0);
    std::lock_guard<std::mutex> lock(bt_task_mutex_);
    if (bt_task_pid_ == child) bt_task_pid_ = -1;
  });
  return {{"t", "result"}, {"ok", true}, {"message", "BT 已启动"}};
  }

void PickerWebConsoleNode::stopBtTask(bool wait_for_exit)
{
  std::lock_guard<std::mutex> operation_lock(bt_task_operation_mutex_);
  {
    std::lock_guard<std::mutex> lock(bt_task_mutex_);
    if (bt_task_pid_ > 0) kill(-bt_task_pid_, SIGINT);
  }
  if (wait_for_exit && bt_task_reader_.joinable()) bt_task_reader_.join();
  }

void PickerWebConsoleNode::stopTask(bool wait_for_exit)
{
  std::lock_guard<std::mutex> operation_lock(task_operation_mutex_);
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    if (task_pid_ > 0 && !task_stopping_) {
      kill(-task_pid_, SIGINT);
      task_stopping_ = true;
      task_stop_requested_ = std::chrono::steady_clock::now();
      appendTaskLogLocked("已向任务进程组发送 SIGINT");
    }
  }
  if (wait_for_exit && task_reader_.joinable()) task_reader_.join();
  }

void PickerWebConsoleNode::monitorTask(pid_t child, int log_fd)
{
  std::string pending;
  char buffer[2048];
  int status = 0;
  auto forced_stop_at = std::chrono::steady_clock::time_point::max();
  while (true) {
    pollfd descriptor{log_fd, POLLIN | POLLHUP, 0};
    const int ready = poll(&descriptor, 1, 200);
    if (ready > 0 && (descriptor.revents & (POLLIN | POLLHUP))) {
      const auto count = read(log_fd, buffer, sizeof(buffer));
      if (count > 0) {
        pending.append(buffer, static_cast<size_t>(count));
        size_t newline = 0;
        while ((newline = pending.find('\n')) != std::string::npos) {
          const auto line = pending.substr(0, newline);
          if (!line.empty()) appendTaskLog(line);
          pending.erase(0, newline + 1U);
        }
      }
    }
    const auto waited = waitpid(child, &status, WNOHANG);
    if (waited == child) break;
    if (waited < 0 && errno != EINTR) break;
    {
      std::lock_guard<std::mutex> lock(task_mutex_);
      if (task_stopping_ && forced_stop_at == std::chrono::steady_clock::time_point::max()) {
        forced_stop_at = task_stop_requested_ + std::chrono::seconds(22);
      }
    }
    if (std::chrono::steady_clock::now() >= forced_stop_at) {
      kill(-child, SIGKILL);
      forced_stop_at = std::chrono::steady_clock::time_point::max();
      appendTaskLog("任务优雅退出超时，已发送 SIGKILL");
    }
  }
  if (!pending.empty()) appendTaskLog(pending);
  close(log_fd);
  bool task_exited = false;
  {
    std::lock_guard<std::mutex> lock(task_mutex_);
    if (task_pid_ == child) {
      task_pid_ = -1;
      task_stopping_ = false;
      task_mode_ = "idle";
      task_exited = true;
      appendTaskLogLocked("任务进程已退出");
    }
  }
  if (task_exited) {
    // launch 进程退出时动作服务可能直接消失，没有机会发布终态状态。
    route_active_.store(false);
    std::lock_guard<std::mutex> data_lock(data_mutex_);
    route_stage_.clear();
    route_message_.clear();
    route_next_node_ = 0;
  }
  }

void PickerWebConsoleNode::appendTaskLog(const std::string & line)
{
  std::lock_guard<std::mutex> lock(task_mutex_);
  appendTaskLogLocked(line);
  }

void PickerWebConsoleNode::appendTaskLogLocked(const std::string & line)
{
  task_logs_.push_back(line);
  while (task_logs_.size() > 100U) task_logs_.pop_front();
  }

void PickerWebConsoleNode::releaseTeleop(const std::string & client)
{
  std::lock_guard<std::mutex> lock(teleop_mutex_);
  if (manual_owner_ == client) {
    manual_owner_.clear();
    manual_active_.store(false);
    publishStop();
  }
  }

void PickerWebConsoleNode::stopTeleop()
{
  std::lock_guard<std::mutex> lock(teleop_mutex_);
  manual_owner_.clear();
  manual_active_.store(false);
  publishStop();
}

void PickerWebConsoleNode::publishStop()
{
  geometry_msgs::msg::Twist stop;
  cmd_pub_->publish(stop);
  }

void PickerWebConsoleNode::checkTeleopWatchdog()
{
  std::lock_guard<std::mutex> lock(teleop_mutex_);
  if (manual_active_.load() && std::chrono::steady_clock::now() - manual_last_command_ >
    std::chrono::milliseconds(600))
  {
    manual_owner_.clear();
    manual_active_.store(false);
    publishStop();
  }
}

}  // namespace picker_studio::web_detail
