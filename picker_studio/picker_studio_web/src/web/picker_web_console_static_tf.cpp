#include "picker_web_console_node_internal.hpp"
#include "static_tf_config.hpp"

#include <algorithm>
#include <cmath>

namespace picker_studio::web_detail
{
namespace
{

std::filesystem::path staticTfPath()
{
  return ProjectPaths::configRoot() / "picker_launch/static_tf.yaml";
}

Json runtimeEntry(const StaticTfEntry & configured, const std::string & child_frame,
  const tf2_ros::Buffer & buffer, std::string & status)
{
  try {
    const auto transform = buffer.lookupTransform("base_link", child_frame, tf2::TimePointZero);
    const auto & translation = transform.transform.translation;
    const auto & rotation = transform.transform.rotation;
    tf2::Matrix3x3 matrix(tf2::Quaternion(rotation.x, rotation.y, rotation.z, rotation.w));
    double roll = 0.0;
    double pitch = 0.0;
    double yaw = 0.0;
    matrix.getRPY(roll, pitch, yaw);
    Json runtime = {
      {"parent_frame", configured.parent_frame}, {"child_frame", configured.child_frame},
      {"x", translation.x}, {"y", translation.y}, {"z", translation.z},
      {"roll_deg", roll * 180.0 / M_PI}, {"pitch_deg", pitch * 180.0 / M_PI},
      {"yaw_deg", yaw * 180.0 / M_PI}};
    const auto close = [](double lhs, double rhs) { return std::abs(lhs - rhs) <= 1e-4; };
    const auto angleClose = [](double lhs, double rhs) {
        const auto difference = std::atan2(
          std::sin((lhs - rhs) * M_PI / 180.0), std::cos((lhs - rhs) * M_PI / 180.0));
        return std::abs(difference) <= 1e-4;
      };
    const bool same = close(runtime["x"].get<double>(), configured.x) &&
      close(runtime["y"].get<double>(), configured.y) &&
      close(runtime["z"].get<double>(), configured.z) &&
      angleClose(runtime["roll_deg"].get<double>(), configured.roll_deg) &&
      angleClose(runtime["pitch_deg"].get<double>(), configured.pitch_deg) &&
      angleClose(runtime["yaw_deg"].get<double>(), configured.yaw_deg);
    status = same ? "active" : "pending_restart";
    return runtime;
  } catch (const tf2::TransformException &) {
    status = "missing";
    return Json::object();
  }
}

}  // namespace

Json PickerWebConsoleNode::staticTfSnapshot()
{
  StaticTfConfig config;
  std::string error;
  if (!loadStaticTfConfig(staticTfPath(), config, error)) {
    return {
      {"configured", Json::object()},
      {"runtime", { {"imu", Json::object()}, {"lidar", Json::object()} }},
      {"status", { {"imu", "invalid"}, {"lidar", "invalid"} }},
      {"restart_required", false}, {"error", error}};
  }
  const auto configured = staticTfConfigJson(config);
  std::string imu_status;
  std::string lidar_status;
  const auto imu_runtime = runtimeEntry(config.imu, config.imu.child_frame, tf_buffer_, imu_status);
  const auto lidar_runtime = runtimeEntry(
    config.lidar, config.lidar.child_frame, tf_buffer_, lidar_status);
  return {
    {"configured", configured},
    {"runtime", {{"imu", imu_runtime}, {"lidar", lidar_runtime}}},
    {"status", {{"imu", imu_status}, {"lidar", lidar_status}}},
    {"restart_required", imu_status != "active" || lidar_status != "active"}};
}

Json PickerWebConsoleNode::saveStaticTf(const Json & static_tf)
{
  StaticTfConfig config;
  std::string error;
  if (!validateStaticTfJson(static_tf, config, error)) {
    return {{"t", "result"}, {"ok", false}, {"message", error}};
  }
  if (!saveStaticTfConfigAtomic(staticTfPath(), config, error)) {
    return {{"t", "result"}, {"ok", false}, {"message", error}};
  }
  return {
    {"t", "result"}, {"ok", true}, {"message", "已保存，下次启动传感器生效"},
    {"static_tf", staticTfSnapshot()}};
}

}  // namespace picker_studio::web_detail
