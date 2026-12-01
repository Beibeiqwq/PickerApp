#include "picker_web_console_node_internal.hpp"
#include "picker_studio/web/web_command_router.hpp"

namespace picker_studio::web_detail
{
namespace
{
using Clock = std::chrono::steady_clock;

Json studioResult(bool ok, const char * message)
{
  return {{"t", "result"}, {"ok", ok}, {"message", message}};
}

bool isReadCommand(const std::string & type)
{
  return type == "list_maps" || type == "load_map_edit" || type == "mapping_params_get" ||
    type == "task_config_get" || type == "task_config_validate" || type == "bt_task_status";
}

bool startsMotion(const std::string & type)
{
  return type == "cmd_vel" || type == "goal" || type == "goal_queue" ||
    type == "task_start" || type == "bt_task_start";
}
}  // namespace

void PickerWebConsoleNode::releaseRemoteControl()
{
  if (remote_owner_.empty()) return;
  releaseTeleop(remote_owner_);
  remote_owner_.clear();
  remote_lease_end_ = {};
}

bool PickerWebConsoleNode::remoteControlEnabled(Clock::time_point now) const
{
  return !remote_requires_local_authorization_ || now < remote_window_end_;
}

void PickerWebConsoleNode::expireRemoteControl()
{
  const auto now = Clock::now();
  if (!remoteControlEnabled(now) || now >= remote_lease_end_) releaseRemoteControl();
}

void PickerWebConsoleNode::releaseConsole(const std::string & client)
{
  std::lock_guard<std::mutex> lock(console_control_mutex_);
  if (remote_owner_ == client) releaseRemoteControl();
  else releaseTeleop(client);
}

Json PickerWebConsoleNode::studioControlStatus()
{
  std::lock_guard<std::mutex> lock(console_control_mutex_);
  const auto now = Clock::now();
  const bool enabled = remote_server_ != nullptr && remoteControlEnabled(now);
  return {{"available", remote_server_ != nullptr}, {"enabled", enabled},
    {"local_authorization_required", remote_requires_local_authorization_},
    {"owner", enabled && now < remote_lease_end_ ? remote_owner_ : ""},
    {"motion_enabled", remote_motion_enabled_},
    {"remaining_seconds", std::max<int64_t>(0,
      std::chrono::duration_cast<std::chrono::seconds>(remote_window_end_ - now).count())}};
}

Json PickerWebConsoleNode::handleConsoleCommand(
  const std::string & client, const Json & message, bool remote)
{
  const auto type = message.value("t", "");
  if (isReadCommand(type)) return handleCommand(client, message);
  if (type == "studio_status") {
    return {{"t", "studio_status"}, {"control", studioControlStatus()}};
  }

  std::unique_lock<std::mutex> lock(console_control_mutex_);
  expireRemoteControl();
  const auto now = Clock::now();
  if (type == "studio_heartbeat") {
    if (remote && remote_owner_ == client) remote_lease_end_ = now + std::chrono::seconds(5);
    return nullptr;
  }
  if (type == "studio_enable" || type == "studio_disable") {
    if (remote) return studioResult(false, "请在现场控制台操作");
    if (!remote_server_) return studioResult(false, "远程入口尚未配置");
    if (!remote_requires_local_authorization_) {
      return studioResult(false, "PickerApp 管理员可直接申请远程控制");
    }
    remote_window_end_ = type == "studio_enable" ? now + std::chrono::hours(8) : Clock::time_point{};
    if (type == "studio_disable") releaseRemoteControl();
    return studioResult(true, type == "studio_enable" ? "远程控制已开放 8 小时" : "已收回远程控制权");
  }
  if (type == "studio_acquire") {
    if (!remote) return studioResult(false, "请从 PickerApp 申请远程控制");
    if (!remoteControlEnabled(now)) return studioResult(false, "等待现场开启远程控制");
    if (manual_active_.load() || (!remote_owner_.empty() && remote_owner_ != client)) {
      return studioResult(false, "车辆控制权已被占用");
    }
    remote_owner_ = client;
    remote_lease_end_ = now + std::chrono::seconds(5);
    return studioResult(true, "已取得远程控制权");
  }
  if (type == "studio_release") {
    if (!remote || remote_owner_ != client) return studioResult(false, "当前会话没有远程控制权");
    releaseRemoteControl();
    return studioResult(true, "已交回远程控制权");
  }

  if (type != "studio_stop" && !isSupportedWebCommand(type)) {
    return studioResult(false, "不支持的操作");
  }
  if (remote) {
    if (remote_owner_ != client) return studioResult(false, "当前处于只读模式，请先取得远程控制权");
    if (!remote_motion_enabled_ && (startsMotion(type) || type == "set_initial_pose" || type == "relocalize")) {
      return studioResult(false, "远程运动控制尚未启用");
    }
    if (type == "cmd_vel") {
      std::lock_guard<std::mutex> task_lock(bt_task_mutex_);
      if (bt_task_pid_ > 0) return studioResult(false, "BT 正在运行，请先停止任务");
    }
    if ((type == "task_start" || type == "bt_task_start") && manual_active_.load()) {
      return studioResult(false, "请先松开遥控摇杆");
    }
  } else if (!remote_owner_.empty() || type == "studio_stop") {
    remote_window_end_ = {};
    releaseRemoteControl();
  }
  if (type == "studio_stop") {
    stopTeleop();
    stopBtTask(false);
    stopTask(false);
    handleCommand(client, Json{{"t", "cancel_goal"}});
    return studioResult(true, "已发送停车和任务停止请求");
  }

  // Keep motion admission and dispatch ordered against a local takeover.
  if (!startsMotion(type)) lock.unlock();
  return handleCommand(client, message);
}

Json PickerWebConsoleNode::handleCommand(const std::string & client, const Json & message)
{
  const auto type = message.value("t", "");
  if (!isSupportedWebCommand(type)) {
    return {{"t", "result"}, {"ok", false}, {"message", "不支持的操作"}};
  }
  if (type == "cmd_vel") {
    if (route_active_.load()) return {{"t", "result"}, {"ok", false}, {"message", "导航运行中，遥控已锁定"}};
    double vx = 0.0, wz = 0.0;
    try {
      vx = std::clamp(message.at("vx").get<double>(), -max_vx_, max_vx_);
      wz = std::clamp(message.at("wz").get<double>(), -max_wz_, max_wz_);
      if (!std::isfinite(vx) || !std::isfinite(wz)) throw std::invalid_argument("velocity");
    } catch (const std::exception &) {
      return {{"t", "result"}, {"ok", false}, {"message", "速度指令无效"}};
    }
    {
      std::lock_guard<std::mutex> lock(teleop_mutex_);
      if (!manual_owner_.empty() && manual_owner_ != client) {
        return {{"t", "result"}, {"ok", false}, {"message", "遥控已被另一个浏览器占用"}};
      }
      manual_owner_ = client;
      manual_last_command_ = std::chrono::steady_clock::now();
      manual_active_.store(true);
      geometry_msgs::msg::Twist command;
      command.linear.x = vx;
      command.angular.z = wz;
      cmd_pub_->publish(command);
    }
    return {{"t", "result"}, {"ok", true}};
  }
  if (type == "cmd_stop") {
    releaseTeleop(client);
    return {{"t", "result"}, {"ok", true}, {"message", "已停车"}};
  }
  if (type == "set_initial_pose") {
    try {
      const double x = message.at("x").get<double>();
      const double y = message.at("y").get<double>();
      const double yaw = message.at("yaw").get<double>();
      if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(yaw) ||
        std::abs(x) > 10000.0 || std::abs(y) > 10000.0 || std::abs(yaw) > 100.0)
      {
        throw std::invalid_argument("pose");
      }
      geometry_msgs::msg::PoseWithCovarianceStamped pose;
      pose.header.stamp = now();
      pose.header.frame_id = "map";
      pose.pose.pose.position.x = x;
      pose.pose.pose.position.y = y;
      pose.pose.pose.orientation.z = std::sin(yaw * 0.5);
      pose.pose.pose.orientation.w = std::cos(yaw * 0.5);
      pose.pose.covariance[0] = 0.25;
      pose.pose.covariance[7] = 0.25;
      pose.pose.covariance[35] = 0.0685;
      initial_pose_pub_->publish(pose);
      return {{"t", "result"}, {"ok", true}, {"message", "机器人初始位置已发布"}};
    } catch (const std::exception &) {
      return {{"t", "result"}, {"ok", false}, {"message", "初始位置无效"}};
    }
  }
  if (type == "relocalize") {
    {
      std::lock_guard<std::mutex> lock(map_library_mutex_);
      if (localization_method_ != "amcl") {
        return {{"t", "result"}, {"ok", false},
          {"message", "当前未使用 AMCL 定位，无法执行手动重定位"}};
      }
    }
    if (!relocalize_client_->wait_for_service(std::chrono::milliseconds(300))) {
      return {{"t", "result"}, {"ok", false},
        {"message", "重定位服务未启动；请确认当前为 AMCL 定位"}};
    }
    auto future = relocalize_client_->async_send_request(std::make_shared<Trigger::Request>());
    if (future.wait_for(std::chrono::seconds(5)) != std::future_status::ready) {
      return {{"t", "result"}, {"ok", false}, {"message", "重定位服务响应超时"}};
    }
    const auto response = future.get();
    return {{"t", "result"}, {"ok", response->success},
      {"message", response->message.empty() ?
          (response->success ? "重定位成功" : "重定位失败") : response->message}};
  }
  if (type == "goal") {
    if (manual_active_.load()) return {{"t", "result"}, {"ok", false}, {"message", "请先松开遥控摇杆"}};
    if (route_active_.load()) return {{"t", "result"}, {"ok", false}, {"message", "已有路网导航任务运行"}};
    if (!route_client_->action_server_is_ready()) {
      return {{"t", "result"}, {"ok", false}, {"message", "路网导航服务尚未启动"}};
    }
    try {
      const int goal_id = message.at("goal_id").get<int>();
      if (goal_id < 0 || goal_id > 65535) throw std::out_of_range("goal_id");
      sendRouteGoal(static_cast<uint16_t>(goal_id));
      return {{"t", "result"}, {"ok", true}, {"message", "导航目标已提交"}};
    } catch (const std::exception &) {
      return {{"t", "result"}, {"ok", false}, {"message", "目标节点无效"}};
    }
  }
  if (type == "goal_queue") {
    if (manual_active_.load() || route_active_.load()) {
      return {{"t", "result"}, {"ok", false}, {"message", "请先停止当前遥控或导航任务"}};
    }
    try {
      const auto ids = message.at("goal_ids");
      if (!ids.is_array() || ids.empty() || ids.size() > 50U) throw std::invalid_argument("queue");
      std::vector<uint16_t> queue;
      for (const auto & value : ids) {
        const int id = value.get<int>();
        if (id < 0 || id > 65535) throw std::out_of_range("goal_id");
        queue.push_back(static_cast<uint16_t>(id));
      }
      {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        route_queue_ = std::move(queue);
      }
      dispatchNextQueuedGoal();
      return {{"t", "result"}, {"ok", true}, {"message", "巡航队列已提交"}};
    } catch (const std::exception &) {
      return {{"t", "result"}, {"ok", false}, {"message", "巡航节点无效"}};
    }
  }
  if (type == "route_add_node") {
    return addRouteNode(message.value("x", 0.0), message.value("y", 0.0), message.value("name", ""));
  }
  if (type == "route_add_edge") {
    try {
      return addRouteEdge(message.at("start_id").get<uint16_t>(), message.at("end_id").get<uint16_t>());
    } catch (const std::exception &) {
      return {{"t", "result"}, {"ok", false}, {"message", "连接节点无效"}};
    }
  }
  if (type == "route_delete_node") {
    return deleteRouteNode(message.value("id", 0));
  }
  if (type == "route_delete_edge") {
    return deleteRouteEdge(message.value("id", 0));
  }
  if (type == "route_adjust_clearance") {
    try {
      std::vector<uint16_t> ids;
      const auto values = message.at("ids");
      if (!values.is_array()) throw std::invalid_argument("ids");
      for (const auto & value : values) ids.push_back(value.get<uint16_t>());
      return adjustRouteClearance(
        ids, message.value("left_target", 0.0), message.value("right_target", 0.0),
        message.value("priority", "left"), message.value("wall_source", "actual"));
    } catch (const std::exception &) {
      return {{"t", "result"}, {"ok", false}, {"message", "批量调整参数无效"}};
    }
  }
  if (type == "route_save") return saveRouteGraph();
  if (type == "virtual_wall_add") return addVirtualWall(message);
  if (type == "virtual_wall_delete") {
    try {
      return deleteVirtualWall(message.at("id").get<uint64_t>());
    } catch (const std::exception &) {
      return {{"t", "result"}, {"ok", false}, {"message", "虚拟墙编号无效"}};
    }
  }
  if (type == "virtual_wall_clear") return clearVirtualWalls();
  if (type == "static_tf_save") {
    return saveStaticTf(message.value("static_tf", Json::object()));
  }
  if (type == "mapping_params_get") {
    return {{"t", "mapping_params"}, {"ok", true}, {"mapping_params", mappingParamsSnapshot()}};
  }
  if (type == "mapping_params_save") {
    return saveMappingParams(message.value("params", Json::object()));
  }
  if (type == "cancel_goal") {
    {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      route_queue_.clear();
    }
    if (route_client_->action_server_is_ready()) route_client_->async_cancel_all_goals();
    return {{"t", "result"}, {"ok", true}, {"message", "已请求取消导航"}};
  }
  if (type == "task_start") {
    const auto mode = message.value("mode", "");
    return startTask(mode, message.value("map_file", ""),
      message.value("localization_method", localization_method_),
      message.value("auto_relocalize", auto_relocalize_));
  }
  if (type == "task_config_get") {
    const auto tasks = warehouse_api_.handle("GET", "/api/v1/tasks", "");
    const auto roadnet = warehouse_api_.handle("GET", "/api/v1/roadnet", "");
    Json cached = {
      {"tasks", tasks.body.value("data", Json::object()).value("tasks", Json::array())},
      {"nodes", roadnet.body.value("data", Json::object()).value("nodes", Json::array())}};
    {
      std::lock_guard<std::mutex> lock(config_mutex_);
      task_config_cache_ = cached;
    }
    return { {"t", "task_config"}, {"ok", tasks.status == 200 && roadnet.status == 200},
      {"tasks", cached.value("tasks", Json::array())},
      {"nodes", cached.value("nodes", Json::array())},
      {"message", tasks.status == 200 && roadnet.status == 200 ? "" :
        tasks.body.value("error", roadnet.body.value("error", "读取任务配置失败"))}};
  }
  if (type == "task_config_validate" || type == "task_config_save") {
    try {
      const auto request = message.value("config", Json::object());
      const auto response = warehouse_api_.handle(
        type == "task_config_save" ? "PUT" : "POST",
        type == "task_config_save" ? "/api/v1/tasks" : "/api/v1/validate",
        request.dump());
      Json result = response.body;
      result["t"] = "task_config_result";
      result["ok"] = response.status == 200 && result.value("success", false);
      if (type == "task_config_save" && result["ok"].get<bool>()) refreshTaskConfigCache();
      return result;
    } catch (const std::exception & ex) {
      return {{"t", "task_config_result"}, {"ok", false}, {"message", ex.what()}};
    }
  }
  if (type == "bt_task_start") {
    return startBtTask(message.value("start_wp_index", -1), message.value("start_waypoint", ""));
  }
  if (type == "bt_task_stop") {
    stopBtTask(false);
    return {{"t", "result"}, {"ok", true}, {"message", "已发送 BT 停止请求"}};
  }
  if (type == "bt_task_status") {
    const auto current = snapshot();
    return {{"t", "bt_task_status"}, {"ok", true}, {"status", current.state.value("bt_task", Json::object())}};
  }
  if (type == "list_maps") return listMaps();
  if (type == "load_map_edit") return loadMapEdit(message.value("name", ""));
  if (type == "save_map_edit") {
    return saveMapEdit(message.value("name", ""), message.value("src", ""),
      message.value("pixels_b64", ""));
  }
  if (type == "save_map_edit_virtual_walls") {
    return saveMapEditVirtualWalls(message.value("name", ""),
      message.value("walls", Json::array()));
  }
  if (type == "select_map") return selectMap(message.value("path", ""));
  if (type == "rename_map") {
    return renameMap(message.value("name", ""), message.value("new_name", ""));
  }
  if (type == "delete_map") return deleteMap(message.value("name", ""));
  if (type == "task_stop") {
    stopTask(false);
    return {{"t", "result"}, {"ok", true}, {"message", "已发送 SIGINT，等待任务退出"}};
  }
  if (type == "save_map") {
    return saveMap(message.value("name", "picker_map"));
  }
  if (type == "serialize_map") {
    return serializeMap(message.value("name", "picker_pose_graph"));
  }
  return {{"t", "result"}, {"ok", false}, {"message", "不支持的操作"}};
  }

}  // namespace picker_studio::web_detail
