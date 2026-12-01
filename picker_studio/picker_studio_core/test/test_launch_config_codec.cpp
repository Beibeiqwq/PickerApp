#include <chrono>
#include <filesystem>

#include <gtest/gtest.h>
#include <yaml-cpp/yaml.h>

#include "picker_studio/codec/launch_config_codec.hpp"

namespace picker_studio
{

namespace
{

std::string tempFile()
{
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  return (std::filesystem::temp_directory_path() /
    ("picker_launch_config_" + std::to_string(stamp) + ".yaml")).string();
}

}  // namespace

TEST(LaunchConfigCodec, PreservesLocalizationAndEkfOptions)
{
  const std::string filepath = tempFile();
  PickerCarRoadnetLaunchConfig input;
  input.use_localization = "false";
  input.use_ekf = "true";

  LaunchConfigCodec codec;
  std::string error;
  ASSERT_TRUE(codec.saveToFile(filepath, input, error)) << error;

  PickerCarRoadnetLaunchConfig output;
  ASSERT_TRUE(codec.loadFromFile(filepath, output, error)) << error;
  EXPECT_EQ(output.use_localization, "false");
  EXPECT_EQ(output.use_ekf, "true");

  const YAML::Node root = YAML::LoadFile(filepath);
  EXPECT_FALSE(root["use_localization"].as<bool>());
  EXPECT_TRUE(root["use_ekf"].as<bool>());
  std::filesystem::remove(filepath);
}

}  // namespace picker_studio
