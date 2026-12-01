#include "picker_studio/model/setting_definition.hpp"

namespace picker_studio
{

std::string settingValueTypeName(const SettingValueType type)
{
  switch (type) {
    case SettingValueType::Boolean:
      return "开关";
    case SettingValueType::Integer:
      return "整数";
    case SettingValueType::Double:
      return "数值";
    case SettingValueType::Path:
      return "路径";
    case SettingValueType::Enum:
      return "选项";
    case SettingValueType::Secret:
      return "敏感文本";
    case SettingValueType::String:
    default:
      return "文本";
  }
}

std::string settingApplyModeName(const SettingApplyMode mode)
{
  switch (mode) {
    case SettingApplyMode::Live:
      return "实时生效";
    case SettingApplyMode::RestartNode:
      return "重启节点";
    case SettingApplyMode::RestartStack:
      return "重启整机";
    case SettingApplyMode::FileOnly:
    default:
      return "仅保存文件";
  }
}

}  // namespace picker_studio
