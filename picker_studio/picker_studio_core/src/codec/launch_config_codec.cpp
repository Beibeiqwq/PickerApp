#include "picker_studio/codec/launch_config_codec.hpp"

#include <filesystem>
#include <fstream>

#include <yaml-cpp/yaml.h>

namespace picker_studio
{

namespace
{

std::string readString(const YAML::Node & node, const char * key, const std::string & fallback)
{
  return node[key] ? node[key].as<std::string>() : fallback;
}

std::string readBoolString(const YAML::Node & node, const char * key, const std::string & fallback)
{
  return node[key] ? (node[key].as<bool>() ? "true" : "false") : fallback;
}

}  // namespace

bool LaunchConfigCodec::loadFromFile(const std::string & filepath, PickerCarRoadnetLaunchConfig & config, std::string & error) const
{
  try {
    const auto root = YAML::LoadFile(filepath);
    config.use_sim_time = readBoolString(root, "use_sim_time", config.use_sim_time);
    config.config_dir = readString(root, "config_dir", config.config_dir);
    config.map_file = readString(root, "map_file", config.map_file);
    config.nav2_params_file = readString(root, "nav2_params_file", config.nav2_params_file);
    config.slam_params_file = readString(root, "slam_params_file", config.slam_params_file);
    config.roadnet_file = readString(root, "roadnet_file", config.roadnet_file);
    config.autostart = readBoolString(root, "autostart", config.autostart);
    config.use_rviz = readBoolString(root, "use_rviz", config.use_rviz);
    config.use_robot_model_tools = readBoolString(root, "use_robot_model_tools", config.use_robot_model_tools);
    config.use_joint_state_publisher_gui = readBoolString(root, "use_joint_state_publisher_gui", config.use_joint_state_publisher_gui);
    config.publish_static_base_tf = readBoolString(root, "publish_static_base_tf", config.publish_static_base_tf);
    config.use_localization = readBoolString(root, "use_localization", config.use_localization);
    config.use_ekf = readBoolString(root, "use_ekf", config.use_ekf);
    config.nodes.clear();
    if (root["nodes"]) {
      for (const auto & node : root["nodes"]) {
        LaunchNodeConfig item;
        item.name = readString(node, "name", "");
        item.enabled = node["enabled"] ? node["enabled"].as<bool>() : true;
        item.delay_seconds = readString(node, "delay_seconds", "0.0");
        item.package = readString(node, "package", "");
        item.executable = readString(node, "executable", "");
        item.parameters_file = readString(node, "parameters_file", "");
        item.namespace_name = readString(node, "namespace", "");
        config.nodes.push_back(std::move(item));
      }
    }
    return true;
  } catch (const std::exception & ex) {
    error = ex.what();
    return false;
  }
}

bool LaunchConfigCodec::saveToFile(const std::string & filepath, const PickerCarRoadnetLaunchConfig & config, std::string & error) const
{
  try {
    YAML::Node root;
    root["use_sim_time"] = config.use_sim_time;
    root["config_dir"] = config.config_dir;
    root["map_file"] = config.map_file;
    root["nav2_params_file"] = config.nav2_params_file;
    root["slam_params_file"] = config.slam_params_file;
    root["roadnet_file"] = config.roadnet_file;
    root["autostart"] = config.autostart;
    root["use_rviz"] = config.use_rviz;
    root["use_robot_model_tools"] = config.use_robot_model_tools;
    root["use_joint_state_publisher_gui"] = config.use_joint_state_publisher_gui;
    root["publish_static_base_tf"] = config.publish_static_base_tf;
    root["use_localization"] = config.use_localization;
    root["use_ekf"] = config.use_ekf;
    for (const auto & node : config.nodes) {
      YAML::Node item;
      item["name"] = node.name;
      item["enabled"] = node.enabled;
      item["delay_seconds"] = node.delay_seconds;
      item["package"] = node.package;
      item["executable"] = node.executable;
      item["parameters_file"] = node.parameters_file;
      item["namespace"] = node.namespace_name;
      root["nodes"].push_back(item);
    }
    std::ofstream out(filepath);
    out << root;
    return true;
  } catch (const std::exception & ex) {
    error = ex.what();
    return false;
  }
}

}  // namespace picker_studio
