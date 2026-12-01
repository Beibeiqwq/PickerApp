#include "picker_studio/model/control_center_model.hpp"

#include <filesystem>
#include <set>

namespace picker_studio
{

std::string ControlEntry::commandText(const std::string & workspace_root) const
{
  std::string command;
  if (kind == ControlEntryKind::RosLaunch) {
    command = "ros2 launch " + package + " " + executable;
  } else if (kind == ControlEntryKind::PackageBuild) {
    command = "colcon build --packages-select " + package;
  } else {
    command = (script.size() >= 3U && script.compare(script.size() - 3U, 3U, ".py") == 0 ?
      "python3 " : "bash ") + workspace_root + "/" + script;
  }
  for (const auto & argument : arguments) {
    command += " " + argument;
  }
  return command;
}

std::string controlEntryKindName(const ControlEntryKind kind)
{
  switch (kind) {
    case ControlEntryKind::RosLaunch:
      return "ROS Launch";
    case ControlEntryKind::BuildScript:
      return "构建脚本";
    case ControlEntryKind::PackageBuild:
      return "功能包构建";
    case ControlEntryKind::Tool:
      return "系统工具";
    case ControlEntryKind::Script:
    default:
      return "运行脚本";
  }
}

std::string controlRiskName(const ControlRisk risk)
{
  switch (risk) {
    case ControlRisk::Confirm:
      return "需确认";
    case ControlRisk::Disabled:
      return "禁止执行";
    case ControlRisk::Normal:
    default:
      return "普通";
  }
}

bool isApprovedControlScript(const ControlEntryKind kind, const std::string & script)
{
  const std::filesystem::path relative(script);
  if (script.empty() || relative.is_absolute() || relative.lexically_normal() != relative) return false;
  for (const auto & component : relative) {
    if (component == "..") return false;
  }

  if (kind == ControlEntryKind::Script) {
    static const std::set<std::string> approved{
      "run/run_picker_3d_400.sh",
      "run/run_picker_3d_6axis.sh",
      "run/run_picker_arm_claw_camera.sh",
      "run/run_picker_arm_device.sh",
      "run/run_picker_arm_host.sh",
      "run/run_picker_arm_sensor.sh",
      "run/run_picker_arm_upper_camera.sh",
      "run/run_picker_car_aruco_location.sh",
      "run/run_picker_car_device.sh",
      "run/run_picker_car_sensor.sh",
      "run/run_picker_controller.sh",
      "run/run_picker_launch.sh",
      "run/run_picker_movit2_400_config_demo.sh",
      "run/run_picker_movit2_400_config_demo_unuse_rviz.sh",
      "run/run_picker_movit2_6axis_config_demo.sh",
      "run/run_picker_nav2.sh",
      "run/run_picker_tts.sh",
    };
    return approved.count(script) != 0U;
  }
  if (kind == ControlEntryKind::BuildScript) {
    static const std::set<std::string> approved{
      "run/bd/build_picker_3d_400.sh",
      "run/bd/build_picker_3d_6axis.sh",
      "run/bd/build_picker_arm_claw_camera_cpp.sh",
      "run/bd/build_picker_arm_device_cpp.sh",
      "run/bd/build_picker_arm_host_cpp.sh",
      "run/bd/build_picker_arm_sensor_cpp.sh",
      "run/bd/build_picker_arm_upper_camera_cpp.sh",
      "run/bd/build_picker_car_aruco_location_cpp.sh",
      "run/bd/build_picker_car_device_cpp.sh",
      "run/bd/build_picker_car_sensor_cpp.sh",
      "run/bd/build_picker_controller.sh",
      "run/bd/build_picker_interfaces.sh",
      "run/bd/build_picker_launch.sh",
      "run/bd/build_picker_moveit2_400_config.sh",
      "run/bd/build_picker_moveit2_6axis_config.sh",
      "run/bd/build_picker_nav2.sh",
      "run/bd/build_picker_tts.sh",
    };
    return approved.count(script) != 0U;
  }
  if (kind == ControlEntryKind::Tool) {
    static const std::set<std::string> approved{
      "run/picker_config_checker.py",
      "run/gpu_check.sh",
      "run/mali_diagnostic.sh",
    };
    return approved.count(script) != 0U;
  }
  return false;
}

}  // namespace picker_studio
