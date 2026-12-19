#include <gtest/gtest.h>
#include <stdexcept>

#include "navigation_launch.hpp"

namespace picker_studio::web_detail
{

TEST(NavigationLaunch, UsesVehicleCartographerArguments)
{
  const auto arguments = navigationLaunchArguments({"/map/a.yaml", "/map/a.geojson",
    "cartographer", "/map/a.posegraph", true});
  EXPECT_EQ(arguments, (std::vector<std::string>{
    "ros2", "launch", "picker_launch", "picker_car_roadnet.launch.py",
    "map_file:=/map/a.yaml", "roadnet_file:=/map/a.geojson",
    "localization_backend:=cartographer", "localization_map_file:=/map/a.yaml"}));
}

TEST(NavigationLaunch, PreservesAmclAndSlamToolboxArguments)
{
  for (const auto & method : {"amcl", "slam_toolbox"}) {
    const auto arguments = navigationLaunchArguments({"/map/a.yaml", "/map/a.geojson",
      method, "/map/a.posegraph", true});
    EXPECT_EQ(arguments, (std::vector<std::string>{
      "ros2", "launch", "picker_launch", "picker_car_roadnet.launch.py",
      "map_file:=/map/a.yaml", "web_map_file:=/map/a.yaml", "web_roadnet_file:=/map/a.geojson",
      std::string("localization_method:=") + method,
      std::string("use_auto_relocalize:=") + (std::string_view(method) == "amcl" ? "true" : "false"),
      "slam_posegraph_file:=/map/a.posegraph"}));
  }
}

TEST(NavigationLaunch, RejectsUnknownLocalizationMethod)
{
  EXPECT_FALSE(isSupportedLocalizationMethod("unknown"));
  EXPECT_THROW(navigationLaunchArguments({"a.yaml", "a.geojson", "unknown", "", false}),
    std::invalid_argument);
}

}  // namespace picker_studio::web_detail
