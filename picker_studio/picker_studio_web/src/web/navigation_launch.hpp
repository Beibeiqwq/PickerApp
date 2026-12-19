#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace picker_studio::web_detail
{

struct NavigationLaunchOptions
{
  std::string map_file;
  std::string roadnet_file;
  std::string localization_method;
  std::string posegraph_file;
  bool auto_relocalize{false};
};

bool isSupportedLocalizationMethod(std::string_view method);
std::vector<std::string> navigationLaunchArguments(const NavigationLaunchOptions & options);

}  // namespace picker_studio::web_detail
