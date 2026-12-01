#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include <gtest/gtest.h>

#include "picker_studio/service/project_paths.hpp"

namespace
{

namespace fs = std::filesystem;

class EnvironmentOverride
{
public:
  EnvironmentOverride(const char * name, const std::string & value)
  : name_(name)
  {
    const char * previous = std::getenv(name_);
    if (previous != nullptr) {
      previous_ = previous;
    }
    EXPECT_EQ(setenv(name_, value.c_str(), 1), 0);
  }

  EnvironmentOverride(const char * name, std::nullptr_t)
  : name_(name)
  {
    const char * previous = std::getenv(name_);
    if (previous != nullptr) {
      previous_ = previous;
    }
    EXPECT_EQ(unsetenv(name_), 0);
  }

  ~EnvironmentOverride()
  {
    if (previous_.has_value()) {
      setenv(name_, previous_->c_str(), 1);
    } else {
      unsetenv(name_);
    }
  }

private:
  const char * name_;
  std::optional<std::string> previous_;
};

TEST(ProjectPaths, ResolvesWorkspaceAndConfigOverrides)
{
  const auto root = fs::temp_directory_path() / "picker_project_paths_test";
  const auto config = root / "robot_config";
  const auto maps = root / "robot_maps";
  fs::create_directories(root / "src/picker_studio/picker_studio_core/config");

  EnvironmentOverride workspace("PICKER_WS", root.string());
  EnvironmentOverride config_root("PICKER_CONFIG_ROOT", config.string());
  EnvironmentOverride maps_root("PICKER_MAPS_ROOT", maps.string());
  EnvironmentOverride package_root("PICKER_STUDIO_CONFIG_ROOT", nullptr);

  EXPECT_EQ(picker_studio::ProjectPaths::workspaceRoot(), root);
  EXPECT_EQ(picker_studio::ProjectPaths::configRoot(), config);
  EXPECT_EQ(picker_studio::ProjectPaths::mapsRoot(), maps);
  EXPECT_EQ(picker_studio::ProjectPaths::roadnetFile(),
    config / "route_planner/config/roadnet.geojson");
  EXPECT_EQ(picker_studio::ProjectPaths::nav2ParamsFile(),
    config / "nav2_param/nav2_params.yaml");

  fs::remove_all(root);
}

TEST(ProjectPaths, PrefersCanonicalRfidFileWhenLegacyDiffers)
{
  const auto root = fs::temp_directory_path() / "picker_project_paths_rfid_test";
  const auto legacy = root / "src/picker_studio/picker_studio_core/config/picker_recovery_pose";
  const auto canonical = root / "config/picker_recovery_pose";
  fs::create_directories(legacy);
  fs::create_directories(canonical);
  const auto legacy_file = legacy / "rfid_recovery_poses.yaml";
  const auto canonical_file = canonical / "rfid_recovery_poses.yaml";
  std::ofstream(legacy_file) << "source: legacy\n";

  EnvironmentOverride workspace("PICKER_WS", root.string());
  EnvironmentOverride config_root("PICKER_CONFIG_ROOT", nullptr);
  EnvironmentOverride package_root("PICKER_STUDIO_CONFIG_ROOT", nullptr);
  EnvironmentOverride maps_root("PICKER_MAPS_ROOT", nullptr);

  EXPECT_EQ(picker_studio::ProjectPaths::resolvedRfidRecoveryFile(), legacy_file);
  std::ofstream(canonical_file) << "source: canonical\n";
  EXPECT_EQ(picker_studio::ProjectPaths::resolvedRfidRecoveryFile(), canonical_file);

  fs::remove_all(root);
}

}  // namespace
