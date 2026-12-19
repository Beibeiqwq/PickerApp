#include "picker_studio/service/project_paths.hpp"

#include <cstdlib>
#include <system_error>

#include <ament_index_cpp/get_package_share_directory.hpp>

namespace picker_studio
{

namespace
{

namespace fs = std::filesystem;

fs::path envPath(const char * name)
{
  const char * value = std::getenv(name);
  return value != nullptr && *value != '\0' ? fs::path(value) : fs::path();
}

fs::path absolutePath(const fs::path & path)
{
  if (path.empty()) {
    return {};
  }
  std::error_code error;
  const auto result = fs::absolute(path, error);
  return error ? path : result.lexically_normal();
}

bool isWorkspaceRoot(const fs::path & path)
{
  return fs::exists(path / "src/picker_studio/picker_studio_core/package.xml") ||
         fs::exists(path / "src/picker_studio/picker_studio_core/config");
}

fs::path detectWorkspaceRoot()
{
  const auto configured = envPath("PICKER_WS");
  if (!configured.empty()) {
    return absolutePath(configured);
  }

  std::error_code error;
  auto candidate = fs::current_path(error);
  if (error) {
    return {};
  }
  while (!candidate.empty()) {
    if (isWorkspaceRoot(candidate)) {
      return candidate;
    }
    const auto parent = candidate.parent_path();
    if (parent == candidate) {
      break;
    }
    candidate = parent;
  }
  return fs::current_path(error);
}

}  // namespace

fs::path ProjectPaths::workspaceRoot()
{
  return detectWorkspaceRoot();
}

fs::path ProjectPaths::packageConfigRoot()
{
  const auto configured = envPath("PICKER_STUDIO_CONFIG_ROOT");
  if (!configured.empty()) {
    return absolutePath(configured);
  }

  const auto workspace = workspaceRoot();
  const auto source_config = workspace / "src/picker_studio/picker_studio_core/config";
  if (fs::exists(source_config)) {
    return source_config;
  }

  try {
    return fs::path(ament_index_cpp::get_package_share_directory("picker_studio_core")) /
           "config";
  } catch (const std::exception &) {
    // Fall through to the workspace install layout for environments without an index.
  }

  const auto installed_config =
    workspace / "install/picker_studio_core/share/picker_studio_core/config";
  if (fs::exists(installed_config)) {
    return installed_config;
  }

  return source_config;
}

fs::path ProjectPaths::configRoot()
{
  return configRoot(workspaceRoot());
}

fs::path ProjectPaths::configRoot(const fs::path & workspace)
{
  const auto configured = envPath("PICKER_CONFIG_ROOT");
  return configured.empty() ? workspace / "config" : absolutePath(configured);
}

fs::path ProjectPaths::mapsRoot()
{
  const auto configured = envPath("PICKER_MAPS_ROOT");
  return configured.empty() ? workspaceRoot() / "map" : absolutePath(configured);
}

fs::path ProjectPaths::defaultMapFile()
{
  const auto configured = envPath("PICKER_DEFAULT_MAP_FILE");
  return configured.empty() ? mapsRoot() / "a123/a123.yaml" : absolutePath(configured);
}

fs::path ProjectPaths::warehouseLayoutFile()
{
  return packageConfigRoot() / "warehouse_layout.yaml";
}

fs::path ProjectPaths::roadnetFile()
{
  return configRoot() / kRoadnetRelativePath;
}

fs::path ProjectPaths::btTaskFile()
{
  return configRoot() / kBtTaskRelativePath;
}

fs::path ProjectPaths::pconfigFile()
{
  return configRoot() / kPconfigRelativePath;
}

fs::path ProjectPaths::launchConfigFile()
{
  return configRoot() / "launch/picker_car_roadnet.launch.yaml";
}

fs::path ProjectPaths::rfidRecoveryFile()
{
  return configRoot() / "recovery/rfid_recovery_poses.yaml";
}

fs::path ProjectPaths::legacyRfidRecoveryFile()
{
  return packageConfigRoot() / "recovery/rfid_recovery_poses.yaml";
}

fs::path ProjectPaths::resolvedRfidRecoveryFile()
{
  const auto canonical = rfidRecoveryFile();
  if (fs::exists(canonical)) {
    return canonical;
  }
  const auto legacy = legacyRfidRecoveryFile();
  return fs::exists(legacy) ? legacy : canonical;
}

fs::path ProjectPaths::recoveryParamsFile()
{
  return configRoot() / "recovery/recovery_location.yaml";
}

fs::path ProjectPaths::nav2ParamsFile()
{
  return configRoot() / "navigation/nav2/nav2_params.yaml";
}

}  // namespace picker_studio
