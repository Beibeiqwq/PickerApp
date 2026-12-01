#pragma once

#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

namespace picker_studio::web_detail
{

using Json = nlohmann::json;

Json loadMappingParams(const std::filesystem::path & path, std::string & error);

bool saveMappingParamsAtomic(
  const std::filesystem::path & path, const Json & values, Json & saved, std::string & error);

}  // namespace picker_studio::web_detail
