#pragma once

#include <filesystem>

namespace picker_studio
{

// Resolves mutable workspace data and package-owned resources without embedding
// a developer-specific checkout path in the application.
class ProjectPaths
{
public:
  static std::filesystem::path workspaceRoot();
  static std::filesystem::path packageConfigRoot();
  static std::filesystem::path configRoot();
  static std::filesystem::path configRoot(const std::filesystem::path & workspace);
  static std::filesystem::path mapsRoot();
  static std::filesystem::path defaultMapFile();

  static std::filesystem::path warehouseLayoutFile();
  static constexpr const char * kRoadnetRelativePath = "route_planning/roadnet.geojson";
  static constexpr const char * kBtTaskRelativePath = "behavior_tree/picker_bt_main/task_waypoints.yaml";
  static constexpr const char * kPconfigRelativePath = "vehicle/driver/pconfig_private.cfg";

  static std::filesystem::path roadnetFile();
  static std::filesystem::path btTaskFile();
  static std::filesystem::path pconfigFile();
  static std::filesystem::path launchConfigFile();
  static std::filesystem::path rfidRecoveryFile();
  static std::filesystem::path legacyRfidRecoveryFile();
  static std::filesystem::path resolvedRfidRecoveryFile();
  static std::filesystem::path recoveryParamsFile();
  static std::filesystem::path nav2ParamsFile();
};

}  // namespace picker_studio
