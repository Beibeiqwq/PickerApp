#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include <gtest/gtest.h>

#include "picker_studio/service/project_paths.hpp"
#include "picker_studio/service/settings_repository.hpp"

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
  EnvironmentOverride default_map("PICKER_DEFAULT_MAP_FILE", nullptr);
  EXPECT_EQ(picker_studio::ProjectPaths::defaultMapFile(), maps / "a123/a123.yaml");
  {
    const auto custom_map = maps / "warehouse/warehouse.yaml";
    EnvironmentOverride override_map("PICKER_DEFAULT_MAP_FILE", custom_map.string());
    EXPECT_EQ(picker_studio::ProjectPaths::defaultMapFile(), custom_map);
  }
  EXPECT_EQ(picker_studio::ProjectPaths::btTaskFile(),
    config / "behavior_tree/picker_bt_main/task_waypoints.yaml");
  EXPECT_EQ(picker_studio::ProjectPaths::pconfigFile(), config / "vehicle/driver/pconfig_private.cfg");
  EXPECT_EQ(picker_studio::ProjectPaths::launchConfigFile(), config / "launch/picker_car_roadnet.launch.yaml");
  EXPECT_EQ(picker_studio::ProjectPaths::roadnetFile(),
    config / "route_planning/roadnet.geojson");
  EXPECT_EQ(picker_studio::ProjectPaths::nav2ParamsFile(),
    config / "navigation/nav2/nav2_params.yaml");

  fs::remove_all(root);
}

TEST(ProjectPaths, PrefersCanonicalRfidFileWhenLegacyDiffers)
{
  const auto root = fs::temp_directory_path() / "picker_project_paths_rfid_test";
  const auto legacy = root / "src/picker_studio/picker_studio_core/config/recovery";
  const auto canonical = root / "config/recovery";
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

TEST(ProjectPaths, SettingsRepositoryUsesExternalConfigForScanSaveAndRestore)
{
  const auto root = fs::temp_directory_path() / "picker_settings_external_config_test";
  const auto workspace = root / "workspace";
  const auto config = root / "robot_config";
  const auto file = config / "vehicle/driver/pconfig.cfg";
  fs::create_directories(workspace);
  fs::create_directories(file.parent_path());
  std::ofstream(file) << "[Car]\ncar_length=850\n";
  EnvironmentOverride config_root("PICKER_CONFIG_ROOT", config.string());

  picker_studio::SettingsRepository repository(workspace.string());
  std::string error;
  auto settings = repository.scan(error);
  ASSERT_TRUE(error.empty()) << error;
  ASSERT_EQ(settings.size(), 1U);
  EXPECT_EQ(settings.front().relative_path, "config/vehicle/driver/pconfig.cfg");
  settings.front().value = "900";
  ASSERT_TRUE(repository.save(settings, error)) << error;
  EXPECT_TRUE(fs::exists(fs::path(repository.lastBackupPath()) / "config/vehicle/driver/pconfig.cfg"));
  ASSERT_TRUE(repository.restoreLastBackup(error)) << error;
  const auto restored = repository.scan(error);
  ASSERT_TRUE(error.empty()) << error;
  ASSERT_EQ(restored.size(), 1U);
  EXPECT_EQ(restored.front().value, "850");
  EXPECT_FALSE(fs::exists(workspace / "config"));
  fs::remove_all(root);
}

}  // namespace
