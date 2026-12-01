#include "picker_studio/service/settings_repository.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <sstream>
#include <utility>

#include "picker_studio/service/project_paths.hpp"
#include "settings_repository_document.hpp"

namespace picker_studio
{
namespace fs = std::filesystem;
using namespace settings_detail;

SettingsRepository::SettingsRepository(std::string workspace_root)
: workspace_root_(std::move(workspace_root))
{
}

std::vector<SettingDefinition> SettingsRepository::scan(std::string & error) const
{
  std::vector<fs::path> files;
  const fs::path workspace(workspace_root_);
  const fs::path config_root = workspace / "config";
  std::error_code ec;
  if (!fs::exists(config_root, ec)) {
    error = "配置目录不存在: " + config_root.string();
    return {};
  }
  for (fs::recursive_directory_iterator it(config_root, ec), end; it != end; it.increment(ec)) {
    if (ec) {
      error = "扫描配置目录失败: " + ec.message();
      return {};
    }
    if (it->is_directory() && it->path().filename() == ".warehouse_editor_backups") {
      it.disable_recursion_pending();
      continue;
    }
    if (it->is_regular_file() && isConfigFile(it->path())) {
      files.push_back(it->path());
    }
  }
  std::sort(files.begin(), files.end());

  std::vector<SettingDefinition> settings;
  for (const auto & file : files) {
    ParsedFile parsed;
    if (!parseConfigFile(file, workspace, parsed, error)) {
      return {};
    }
    for (auto & entry : parsed.settings) {
      settings.push_back(std::move(entry.setting));
    }
  }
  std::sort(settings.begin(), settings.end(), [](const auto & lhs, const auto & rhs) {
    if (lhs.group != rhs.group) {
      return lhs.group < rhs.group;
    }
    if (lhs.relative_path != rhs.relative_path) {
      return lhs.relative_path < rhs.relative_path;
    }
    return lhs.key_path < rhs.key_path;
  });
  return settings;
}

bool SettingsRepository::validate(
  const SettingDefinition & setting,
  const std::string & value,
  std::string & error) const
{
  double numeric_value = 0.0;
  long long integer_value = 0;
  switch (setting.value_type) {
    case SettingValueType::Boolean:
      if (toLower(value) != "true" && toLower(value) != "false") {
        error = setting.label + " 必须为 true 或 false";
        return false;
      }
      break;
    case SettingValueType::Integer:
      if (!parseInteger(value, integer_value)) {
        error = setting.label + " 必须为整数";
        return false;
      }
      numeric_value = static_cast<double>(integer_value);
      break;
    case SettingValueType::Double:
      if (!parseDouble(value, numeric_value)) {
        error = setting.label + " 必须为有效数值";
        return false;
      }
      break;
    case SettingValueType::Enum:
      if (std::find(setting.enum_values.begin(), setting.enum_values.end(), value) ==
        setting.enum_values.end())
      {
        error = setting.label + " 不在允许选项中";
        return false;
      }
      break;
    case SettingValueType::String:
    case SettingValueType::Path:
    case SettingValueType::Secret:
      return true;
  }
  if (setting.minimum && numeric_value < *setting.minimum) {
    error = setting.label + " 不能小于 " + std::to_string(*setting.minimum);
    return false;
  }
  if (setting.maximum && numeric_value > *setting.maximum) {
    error = setting.label + " 不能大于 " + std::to_string(*setting.maximum);
    return false;
  }
  return true;
}

std::string SettingsRepository::diffSummary(const std::vector<SettingDefinition> & settings) const
{
  std::ostringstream output;
  for (const auto & setting : settings) {
    if (!setting.dirty()) {
      continue;
    }
    output << setting.group << " / " << setting.label << '\n'
           << "  " << setting.original_value << " -> " << setting.value << '\n'
           << "  " << setting.relative_path << " ["
           << settingApplyModeName(setting.apply_mode) << "]\n\n";
  }
  const std::string result = output.str();
  return result.empty() ? "没有待保存的修改" : result;
}

const std::string & SettingsRepository::workspaceRoot() const
{
  return workspace_root_;
}

const std::string & SettingsRepository::lastBackupPath() const
{
  return last_backup_path_;
}

std::string SettingsRepository::defaultWorkspaceRoot()
{
  return ProjectPaths::workspaceRoot().string();
}


}  // namespace picker_studio
