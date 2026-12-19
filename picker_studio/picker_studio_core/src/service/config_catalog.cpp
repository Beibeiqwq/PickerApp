#include "picker_studio/service/config_catalog.hpp"

#include <cctype>
#include <algorithm>
#include <filesystem>
#include <system_error>

#include "picker_studio/service/project_paths.hpp"

namespace picker_studio
{

namespace
{

namespace fs = std::filesystem;

std::string toLower(std::string text)
{
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return text;
}

bool startsWith(const std::string & text, const std::string & prefix)
{
  return text.rfind(prefix, 0U) == 0U;
}

bool endsWith(const std::string & text, const std::string & suffix)
{
  if (suffix.size() > text.size()) {
    return false;
  }
  return text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool isSupportedFile(const fs::path & path)
{
  const auto filename = toLower(path.filename().string());
  const auto fullpath = toLower(path.string());
  if (endsWith(filename, ".example.yaml") || endsWith(fullpath, ".launch.py")) {
    return false;
  }

  const auto extension = toLower(path.extension().string());
  return
    extension == ".yaml" ||
    extension == ".yml" ||
    extension == ".cfg" ||
    extension == ".geojson";
}

ConfigEntryKind determineKind(const fs::path & path)
{
  const auto filename = toLower(path.filename().string());
  const auto extension = toLower(path.extension().string());
  if (filename == "roadnet.geojson") {
    return ConfigEntryKind::DedicatedRouteGraph;
  }
  if (filename == "task_waypoints.yaml") {
    return ConfigEntryKind::DedicatedBtTask;
  }
  if (filename == "rfid_recovery_poses.yaml") {
    return ConfigEntryKind::DedicatedRfidRecovery;
  }
  if (filename == "picker_car_roadnet.launch.yaml") {
    return ConfigEntryKind::DedicatedLaunchConfig;
  }
  if (extension == ".cfg") {
    return ConfigEntryKind::Ini;
  }
  return ConfigEntryKind::Yaml;
}

std::string determineGroup(const std::string & relative_path)
{
  if (startsWith(relative_path, "navigation/nav2/") || startsWith(relative_path, "localization/")) {
    return "导航与定位";
  }
  if (startsWith(relative_path, "route_planning/")) {
    return "路网与规划";
  }
  if (startsWith(relative_path, "vehicle/driver/") || startsWith(relative_path, "camera/")) {
    return "车体与传感器";
  }
  if (startsWith(relative_path, "behavior_tree/picker_bt_main/")) {
    return "任务配置";
  }
  if (startsWith(relative_path, "launch/")) {
    return "启动配置";
  }
  if (startsWith(relative_path, "recovery/")) {
    return "恢复定位";
  }
  return "系统配置";
}

}  // namespace

ConfigCatalog::ConfigCatalog(std::string root_path)
: root_path_(std::move(root_path))
{
}

const std::string & ConfigCatalog::rootPath() const
{
  return root_path_;
}

std::vector<ConfigEntry> ConfigCatalog::scan(std::string & error) const
{
  std::vector<ConfigEntry> entries;
  const fs::path root(root_path_);
  std::error_code ec;
  if (!fs::exists(root, ec)) {
    error = "配置目录不存在: " + root_path_;
    return entries;
  }

  for (fs::recursive_directory_iterator it(root, ec), end; it != end; it.increment(ec)) {
    if (ec) {
      error = "扫描配置目录失败: " + ec.message();
      return {};
    }
    if (!it->is_regular_file()) {
      continue;
    }

    const fs::path path = it->path();
    if (!isSupportedFile(path)) {
      continue;
    }

    const auto relative = fs::relative(path, root, ec).generic_string();
    if (ec) {
      error = "计算相对路径失败: " + ec.message();
      return {};
    }

    ConfigEntry entry;
    entry.group_name = determineGroup(relative);
    entry.display_name = relative;
    entry.relative_path = relative;
    entry.absolute_path = path.string();
    entry.kind = determineKind(path);
    entries.push_back(entry);
  }

  std::sort(entries.begin(), entries.end(), [](const ConfigEntry & lhs, const ConfigEntry & rhs) {
    if (lhs.group_name != rhs.group_name) {
      return lhs.group_name < rhs.group_name;
    }
    return lhs.relative_path < rhs.relative_path;
  });

  return entries;
}

std::string ConfigCatalog::defaultRootPath()
{
  return ProjectPaths::configRoot().string();
}

}  // namespace picker_studio
