#pragma once

#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

namespace picker_studio::web_detail
{

using Json = nlohmann::json;

struct StaticTfEntry
{
  std::string parent_frame;
  std::string child_frame;
  double x{0.0};
  double y{0.0};
  double z{0.0};
  double roll_deg{0.0};
  double pitch_deg{0.0};
  double yaw_deg{0.0};
};

struct StaticTfConfig
{
  StaticTfEntry imu;
  StaticTfEntry lidar;
};

StaticTfConfig defaultStaticTfConfig();
Json staticTfConfigJson(const StaticTfConfig & config);

// Accepts the inner object containing only imu/lidar entries. Frame names are
// fixed by the product contract and are filled into the normalized result.
bool validateStaticTfJson(const Json & input, StaticTfConfig & output, std::string & error);

bool loadStaticTfConfig(
  const std::filesystem::path & path, StaticTfConfig & output, std::string & error);

bool saveStaticTfConfigAtomic(
  const std::filesystem::path & path, const StaticTfConfig & config, std::string & error);

}  // namespace picker_studio::web_detail
