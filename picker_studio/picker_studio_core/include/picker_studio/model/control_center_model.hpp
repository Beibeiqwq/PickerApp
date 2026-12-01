#pragma once

#include <string>
#include <vector>

namespace picker_studio
{

enum class ControlEntryKind
{
  RosLaunch,
  Script,
  BuildScript,
  PackageBuild,
  Tool,
};

enum class ControlRisk
{
  Normal,
  Confirm,
  Disabled,
};

struct ControlEntry
{
  std::string id;
  std::string title;
  std::string category;
  ControlEntryKind kind{ControlEntryKind::Script};
  std::string package;
  std::string executable;
  std::string script;
  std::vector<std::string> arguments;
  std::vector<std::string> expected_nodes;
  std::string conflict_group;
  ControlRisk risk{ControlRisk::Normal};
  bool enabled{true};

  std::string commandText(const std::string & workspace_root) const;
};

struct ControlProfile
{
  std::string id;
  std::string title;
  std::vector<std::string> entries;
};

struct ControlCenterCatalog
{
  std::vector<ControlEntry> entries;
  std::vector<ControlProfile> profiles;
};

std::string controlEntryKindName(ControlEntryKind kind);
std::string controlRiskName(ControlRisk risk);
bool isApprovedControlScript(ControlEntryKind kind, const std::string & script);

}  // namespace picker_studio
