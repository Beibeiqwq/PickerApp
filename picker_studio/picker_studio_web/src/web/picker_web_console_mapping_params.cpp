#include "picker_web_console_node_internal.hpp"

namespace picker_studio::web_detail
{

Json PickerWebConsoleNode::mappingParamsSnapshot()
{
  std::string error;
  const auto params = loadMappingParams(mapping_params_file_, error);
  return {
    {"method", "slam_toolbox"},
    {"file", mapping_params_file_},
    {"params", params.is_object() ? params : Json::object()},
    {"restart_required", true},
    {"error", error}};
}

Json PickerWebConsoleNode::saveMappingParams(const Json & values)
{
  Json saved;
  std::string error;
  if (!saveMappingParamsAtomic(mapping_params_file_, values, saved, error)) {
    return {{"t", "result"}, {"ok", false}, {"message", error}};
  }
  return {
    {"t", "result"}, {"ok", true},
    {"message", "建图参数已保存，重启建图任务后生效"},
    {"mapping_params", {
      {"method", "slam_toolbox"}, {"file", mapping_params_file_}, {"params", saved},
      {"restart_required", true}, {"error", ""}}}};
}

}  // namespace picker_studio::web_detail
