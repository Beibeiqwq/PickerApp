#pragma once

#include <string>
#include <vector>
#include <QString>

#include "picker_studio/codec/launch_config_codec.hpp"

namespace picker_studio::ui_detail
{
extern const std::string kDefaultWarehouseLayoutPath;
extern const std::string kDefaultRoadnetPath;
extern const std::string kDefaultBtTaskYamlPath;
extern const std::string kDefaultPconfigPrivatePath;
extern const std::string kDefaultRecoveryMapPath;
extern const std::string kDefaultLaunchConfigPath;

QString joinMessages(const std::vector<std::string> & messages);
std::string existingPathOrFallback(const std::string & preferred, const std::string & fallback);
bool filenameIs(const std::string & filepath, const std::string & filename);
PickerCarRoadnetLaunchConfig defaultLaunchConfig();
}  // namespace picker_studio::ui_detail
