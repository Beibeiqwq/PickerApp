#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "picker_studio/model/setting_definition.hpp"

namespace picker_studio
{

class SettingsRepository
{
public:
  explicit SettingsRepository(std::string workspace_root = defaultWorkspaceRoot());

  std::vector<SettingDefinition> scan(std::string & error) const;
  bool validate(
    const SettingDefinition & setting,
    const std::string & value,
    std::string & error) const;
  bool save(std::vector<SettingDefinition> & settings, std::string & error);
  bool restoreLastBackup(std::string & error);
  std::string diffSummary(const std::vector<SettingDefinition> & settings) const;

  const std::string & workspaceRoot() const;
  const std::string & lastBackupPath() const;

  static std::string defaultWorkspaceRoot();

private:
  std::string workspace_root_;
  std::filesystem::path config_root_;
  std::string last_backup_path_;
};

}  // namespace picker_studio
