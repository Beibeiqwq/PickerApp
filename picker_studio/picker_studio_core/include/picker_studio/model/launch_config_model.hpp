#pragma once

#include <string>
#include <vector>

namespace picker_studio
{

struct LaunchNodeConfig
{
  std::string name;
  bool enabled{true};
  std::string delay_seconds{"0.0"};
  std::string package;
  std::string executable;
  std::string parameters_file;
  std::string namespace_name;
};

struct PickerCarRoadnetLaunchConfig
{
  std::string use_sim_time{"false"};
  std::string config_dir;
  std::string map_file;
  std::string nav2_params_file;
  std::string slam_params_file;
  std::string roadnet_file;
  std::string autostart{"true"};
  std::string use_rviz{"false"};
  std::string use_robot_model_tools{"false"};
  std::string use_joint_state_publisher_gui{"false"};
  std::string publish_static_base_tf{"false"};
  std::string use_localization{"true"};
  std::string use_ekf{"false"};
  std::vector<LaunchNodeConfig> nodes;
};

}  // namespace picker_studio
