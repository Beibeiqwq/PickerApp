#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <yaml-cpp/yaml.h>

#include "picker_studio/service/settings_repository.hpp"

namespace picker_studio
{

namespace
{

namespace fs = std::filesystem;

fs::path tempWorkspace()
{
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  return fs::temp_directory_path() / ("picker_settings_" + std::to_string(stamp));
}

void writeFile(const fs::path & path, const std::string & content)
{
  fs::create_directories(path.parent_path());
  std::ofstream output(path);
  ASSERT_TRUE(output.good());
  output << content;
}

std::string readFile(const fs::path & path)
{
  std::ifstream input(path);
  std::ostringstream output;
  output << input.rdbuf();
  return output.str();
}

SettingDefinition * findSetting(
  std::vector<SettingDefinition> & settings,
  const std::string & relative,
  const std::string & key_path)
{
  const auto found = std::find_if(settings.begin(), settings.end(), [&](const auto & setting) {
    return setting.relative_path == relative && setting.key_path == key_path;
  });
  return found == settings.end() ? nullptr : &(*found);
}

}  // namespace

TEST(SettingsRepository, PreservesFormattingAndRestoresBackup)
{
  const fs::path workspace = tempWorkspace();
  const fs::path pconfig = workspace / "config/vehicle/driver/pconfig.cfg";
  const fs::path nav2 = workspace / "config/navigation/nav2/nav2_params.yaml";
  const fs::path gateway = workspace / "config/picker_studio/picker_safety_params.yaml";

  const std::string pconfig_content =
    "# vehicle geometry\n"
    "[Car]\n"
    "car_length=850 # keep this comment\n"
    "# disabled_gain=1.5\n"
    "custom_new_value=abc\n";
  const std::string nav2_content =
    "controller_server:\n"
    "  ros__parameters:\n"
    "    FollowPath:\n"
    "      forward_speed: 0.15  # tuned onsite\n"
    "      # debug_values: [1.0, 2.0]\n"
    "      collision_stop_enabled: true\n";
  const std::string gateway_content =
    "picker_diagnostics:\n"
    "  ros__parameters:\n"
    "    diagnostics.map_timeout_sec: 1.0\n"
    "picker_status_gateway:\n"
    "  ros__parameters:\n"
    "    auth_key: \"secret-value\"\n"
    "    weight_unit: \"g\"\n";
  writeFile(pconfig, pconfig_content);
  writeFile(nav2, nav2_content);
  writeFile(gateway, gateway_content);

  SettingsRepository repository(workspace.string());
  std::string error;
  auto settings = repository.scan(error);
  ASSERT_TRUE(error.empty()) << error;

  auto * car_length = findSetting(settings, "config/vehicle/driver/pconfig.cfg", "Car.car_length");
  auto * custom = findSetting(settings, "config/vehicle/driver/pconfig.cfg", "Car.custom_new_value");
  auto * disabled = findSetting(settings, "config/vehicle/driver/pconfig.cfg", "Car.disabled_gain");
  auto * speed = findSetting(
    settings, "config/navigation/nav2/nav2_params.yaml",
    "controller_server.ros__parameters.FollowPath.forward_speed");
  auto * secret = findSetting(
    settings, "config/picker_studio/picker_safety_params.yaml",
    "picker_status_gateway.ros__parameters.auth_key");
  auto * monitor_timeout = findSetting(
    settings, "config/picker_studio/picker_safety_params.yaml",
    "picker_diagnostics.ros__parameters.diagnostics.map_timeout_sec");
  auto * weight_unit = findSetting(
    settings, "config/picker_studio/picker_safety_params.yaml",
    "picker_status_gateway.ros__parameters.weight_unit");
  ASSERT_NE(car_length, nullptr);
  ASSERT_NE(custom, nullptr);
  ASSERT_NE(disabled, nullptr);
  ASSERT_NE(speed, nullptr);
  ASSERT_NE(secret, nullptr);
  ASSERT_NE(monitor_timeout, nullptr);
  ASSERT_NE(weight_unit, nullptr);
  EXPECT_EQ(custom->value, "abc");
  EXPECT_TRUE(disabled->commented_out);
  EXPECT_FALSE(disabled->dirty());
  EXPECT_TRUE(custom->advanced);
  EXPECT_FALSE(car_length->advanced);
  auto * debug_values = findSetting(
    settings, "config/navigation/nav2/nav2_params.yaml",
    "controller_server.ros__parameters.FollowPath.debug_values");
  ASSERT_NE(debug_values, nullptr);
  EXPECT_TRUE(debug_values->commented_out);
  EXPECT_EQ(debug_values->value, "[1.0, 2.0]");
  EXPECT_EQ(speed->apply_mode, SettingApplyMode::Live);
  EXPECT_EQ(speed->runtime_node, "/controller_server");
  EXPECT_EQ(speed->runtime_parameter, "FollowPath.forward_speed");
  EXPECT_EQ(secret->value_type, SettingValueType::Secret);
  EXPECT_EQ(secret->apply_mode, SettingApplyMode::RestartNode);
  EXPECT_EQ(secret->runtime_node, "/picker_status_gateway");
  EXPECT_EQ(monitor_timeout->apply_mode, SettingApplyMode::RestartNode);
  EXPECT_EQ(monitor_timeout->runtime_node, "/picker_diagnostics");
  EXPECT_EQ(weight_unit->value_type, SettingValueType::Enum);
  EXPECT_EQ(weight_unit->enum_values, (std::vector<std::string>{"kg", "g"}));

  car_length->value = "900";
  speed->value = "0.20";
  ASSERT_TRUE(repository.save(settings, error)) << error;
  ASSERT_FALSE(repository.lastBackupPath().empty());
  EXPECT_TRUE(fs::exists(repository.lastBackupPath()));

  const std::string saved_pconfig = readFile(pconfig);
  EXPECT_NE(saved_pconfig.find("# vehicle geometry"), std::string::npos);
  EXPECT_NE(saved_pconfig.find("car_length=900 # keep this comment"), std::string::npos);
  EXPECT_NE(saved_pconfig.find("custom_new_value=abc"), std::string::npos);
  const std::string saved_nav2 = readFile(nav2);
  EXPECT_NE(saved_nav2.find("forward_speed: 0.20  # tuned onsite"), std::string::npos);
  EXPECT_DOUBLE_EQ(YAML::Load(saved_nav2)["controller_server"]["ros__parameters"]
    ["FollowPath"]["forward_speed"].as<double>(), 0.20);

  ASSERT_TRUE(repository.restoreLastBackup(error)) << error;
  EXPECT_EQ(readFile(pconfig), pconfig_content);
  EXPECT_EQ(readFile(nav2), nav2_content);
  const auto rescanned = repository.scan(error);
  EXPECT_EQ(rescanned.size(), settings.size());
  fs::remove_all(workspace);
}

TEST(SettingsRepository, ValidatesTypeAndRange)
{
  SettingsRepository repository("/tmp");
  SettingDefinition setting;
  setting.label = "电池告警阈值";
  setting.value_type = SettingValueType::Double;
  setting.minimum = 0.0;
  setting.maximum = 100.0;

  std::string error;
  EXPECT_TRUE(repository.validate(setting, "20.5", error));
  EXPECT_FALSE(repository.validate(setting, "invalid", error));
  EXPECT_FALSE(repository.validate(setting, "120", error));
}

}  // namespace picker_studio
