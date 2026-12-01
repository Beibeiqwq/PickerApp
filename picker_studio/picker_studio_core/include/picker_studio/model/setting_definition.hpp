#pragma once

#include <optional>
#include <string>
#include <vector>

namespace picker_studio
{

enum class SettingValueType
{
  Boolean,
  Integer,
  Double,
  String,
  Path,
  Enum,
  Secret,
};

enum class SettingApplyMode
{
  Live,
  RestartNode,
  RestartStack,
  FileOnly,
};

struct SettingDefinition
{
  std::string id;
  std::string group;
  std::string label;
  std::string source_path;
  std::string relative_path;
  std::string key_path;
  std::string key;
  std::string value;
  std::string original_value;
  std::string unit;
  SettingValueType value_type{SettingValueType::String};
  SettingApplyMode apply_mode{SettingApplyMode::FileOnly};
  std::vector<std::string> enum_values;
  std::optional<double> minimum;
  std::optional<double> maximum;
  std::string runtime_node;
  std::string runtime_parameter;
  bool advanced{false};
  bool commented_out{false};

  bool dirty() const
  {
    return !commented_out && value != original_value;
  }
};

std::string settingValueTypeName(SettingValueType type);
std::string settingApplyModeName(SettingApplyMode mode);

}  // namespace picker_studio
