#include "picker_studio/service/settings_repository.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <unordered_map>

#include <yaml-cpp/yaml.h>

#include "settings_repository_document.hpp"

namespace picker_studio
{
namespace fs = std::filesystem;
using namespace settings_detail;

bool SettingsRepository::save(std::vector<SettingDefinition> & settings, std::string & error)
{
  std::unordered_map<std::string, std::vector<SettingDefinition *>> changes_by_file;
  for (auto & setting : settings) {
    if (!setting.dirty()) {
      continue;
    }
    if (!validate(setting, setting.value, error)) {
      return false;
    }
    changes_by_file[setting.source_path].push_back(&setting);
  }
  if (changes_by_file.empty()) {
    return true;
  }

  std::unordered_map<std::string, ParsedFile> outputs;
  for (const auto & [filepath, changes] : changes_by_file) {
    ParsedFile parsed;
    if (!parseConfigFile(filepath, config_root_, parsed, error)) {
      return false;
    }
    for (const auto * change : changes) {
      const auto found = std::find_if(
        parsed.settings.begin(), parsed.settings.end(),
        [&](const ParsedSetting & item) {return item.setting.id == change->id;});
      if (found == parsed.settings.end()) {
        error = "配置文件已变化，找不到字段: " + change->id;
        return false;
      }
      auto & line = parsed.lines[found->line_index];
      line.replace(
        found->value_begin,
        found->value_end - found->value_begin,
        serializeValue(*change, found->quote));
    }
    const std::string content = fileContent(parsed);
    const std::string extension = toLower(fs::path(filepath).extension().string());
    if (extension == ".yaml" || extension == ".yml") {
      try {
        (void)YAML::Load(content);
      } catch (const std::exception & ex) {
        error = "保存后 YAML 校验失败: " + filepath + " error=" + ex.what();
        return false;
      }
    }
    outputs.emplace(filepath, std::move(parsed));
  }

  const fs::path backup_root = config_root_ / ".warehouse_editor_backups" / timestamp();
  std::error_code ec;
  for (const auto & [filepath, parsed] : outputs) {
    (void)parsed;
    const fs::path source(filepath);
    const fs::path relative = fs::relative(source, config_root_, ec);
    if (ec) {
      error = "创建备份相对路径失败: " + ec.message();
      return false;
    }
    const fs::path backup = backup_root / "config" / relative;
    fs::create_directories(backup.parent_path(), ec);
    if (ec) {
      error = "创建备份目录失败: " + ec.message();
      return false;
    }
    fs::copy_file(source, backup, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      error = "备份配置失败: " + source.string() + " error=" + ec.message();
      return false;
    }
  }

  for (const auto & [filepath, parsed] : outputs) {
    const fs::path target(filepath);
    const fs::path temporary = target.string() + ".warehouse_editor.tmp";
    {
      std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
      if (!output.is_open()) {
        error = "无法写入临时配置: " + temporary.string();
        return false;
      }
      output << fileContent(parsed);
      if (!output.good()) {
        error = "写入临时配置失败: " + temporary.string();
        return false;
      }
    }
    fs::rename(temporary, target, ec);
    if (ec) {
      error = "替换配置文件失败: " + target.string() + " error=" + ec.message();
      return false;
    }
  }

  last_backup_path_ = backup_root.string();
  for (auto & setting : settings) {
    if (setting.dirty()) {
      setting.original_value = setting.value;
    }
  }
  return true;
}

bool SettingsRepository::restoreLastBackup(std::string & error)
{
  if (last_backup_path_.empty()) {
    error = "当前会话还没有可恢复的配置备份";
    return false;
  }
  const fs::path backup_root = fs::path(last_backup_path_) / "config";
  std::error_code ec;
  if (!fs::exists(backup_root, ec)) {
    error = "备份目录不存在: " + last_backup_path_;
    return false;
  }
  for (fs::recursive_directory_iterator it(backup_root, ec), end; it != end; it.increment(ec)) {
    if (ec) {
      error = "读取备份失败: " + ec.message();
      return false;
    }
    if (!it->is_regular_file()) {
      continue;
    }
    const fs::path relative = fs::relative(it->path(), backup_root, ec);
    if (ec) {
      error = "恢复配置相对路径失败: " + ec.message();
      return false;
    }
    const fs::path target = config_root_ / relative;
    fs::create_directories(target.parent_path(), ec);
    fs::copy_file(it->path(), target, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      error = "恢复配置失败: " + target.string() + " error=" + ec.message();
      return false;
    }
  }
  return true;
}


}  // namespace picker_studio
