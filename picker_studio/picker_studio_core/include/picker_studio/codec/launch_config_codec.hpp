#pragma once

#include "picker_studio/model/launch_config_model.hpp"

#include <string>

namespace picker_studio
{

class LaunchConfigCodec
{
public:
  bool loadFromFile(const std::string & filepath, PickerCarRoadnetLaunchConfig & config, std::string & error) const;
  bool saveToFile(const std::string & filepath, const PickerCarRoadnetLaunchConfig & config, std::string & error) const;
};

}  // namespace picker_studio
