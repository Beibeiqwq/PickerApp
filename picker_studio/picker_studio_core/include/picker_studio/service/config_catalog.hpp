#pragma once

#include <string>
#include <vector>

namespace picker_studio
{

enum class ConfigEntryKind
{
  Yaml,
  Ini,
  DedicatedRouteGraph,
  DedicatedBtTask,
  DedicatedRfidRecovery,
  DedicatedLaunchConfig,
};

struct ConfigEntry
{
  std::string group_name;
  std::string display_name;
  std::string relative_path;
  std::string absolute_path;
  ConfigEntryKind kind{ConfigEntryKind::Yaml};
};

class ConfigCatalog
{
public:
  explicit ConfigCatalog(std::string root_path = defaultRootPath());

  const std::string & rootPath() const;
  std::vector<ConfigEntry> scan(std::string & error) const;

  static std::string defaultRootPath();

private:
  std::string root_path_;
};

}  // namespace picker_studio
