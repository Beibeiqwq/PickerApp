#include "navigation_launch.hpp"

#include <stdexcept>

namespace picker_studio::web_detail
{

bool isSupportedLocalizationMethod(std::string_view method)
{
  return method == "cartographer" || method == "slam_toolbox" || method == "amcl";
}

std::vector<std::string> navigationLaunchArguments(const NavigationLaunchOptions & options)
{
  if (!isSupportedLocalizationMethod(options.localization_method)) {
    throw std::invalid_argument("定位方式无效: " + options.localization_method);
  }

  std::vector<std::string> arguments = {
    "ros2", "launch", "picker_launch", "picker_car_roadnet.launch.py",
    "map_file:=" + options.map_file};
  if (options.localization_method == "cartographer") {
    arguments.push_back("roadnet_file:=" + options.roadnet_file);
    arguments.push_back("localization_backend:=cartographer");
    arguments.push_back("localization_map_file:=" + options.map_file);
    return arguments;
  }

  arguments.push_back("web_map_file:=" + options.map_file);
  arguments.push_back("web_roadnet_file:=" + options.roadnet_file);
  arguments.push_back("localization_method:=" + options.localization_method);
  arguments.push_back(std::string("use_auto_relocalize:=") +
    (options.auto_relocalize && options.localization_method == "amcl" ? "true" : "false"));
  if (!options.posegraph_file.empty()) {
    arguments.push_back("slam_posegraph_file:=" + options.posegraph_file);
  }
  return arguments;
}

}  // namespace picker_studio::web_detail
