#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "picker_studio/model/setting_definition.hpp"

namespace picker_studio::settings_detail
{

struct ParsedSetting
{
  SettingDefinition setting;
  std::size_t line_index{0};
  std::size_t value_begin{0};
  std::size_t value_end{0};
  char quote{0};
};

struct ParsedFile
{
  std::vector<std::string> lines;
  std::vector<ParsedSetting> settings;
  bool trailing_newline{false};
};

std::string toLower(std::string value);
bool isConfigFile(const std::filesystem::path & path);
bool parseInteger(const std::string & value, long long & output);
bool parseDouble(const std::string & value, double & output);
bool parseConfigFile(
  const std::filesystem::path & path,
  const std::filesystem::path & workspace_root,
  ParsedFile & document,
  std::string & error);
std::string serializeValue(const SettingDefinition & setting, char quote);
std::string fileContent(const ParsedFile & document);
std::string timestamp();

}  // namespace picker_studio::settings_detail
