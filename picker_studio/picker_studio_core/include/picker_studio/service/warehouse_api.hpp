#pragma once

#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

namespace picker_studio
{

struct ApiResponse
{
  int status{200};
  nlohmann::json body{nlohmann::json::object()};
};

class WarehouseApi
{
public:
  explicit WarehouseApi(std::string workspace_root);

  ApiResponse handle(
    const std::string & method,
    const std::string & target,
    const std::string & body);

  const std::string & workspaceRoot() const;

private:
  ApiResponse getTasks();
  ApiResponse putTasks(const nlohmann::json & request);
  ApiResponse getRoadnet();
  ApiResponse putRoadnet(const nlohmann::json & request);
  ApiResponse validate(const nlohmann::json & request);
  bool loadLayout(class WarehouseLayout & layout, std::string & error) const;
  ApiResponse validateLayout(const class WarehouseLayout & layout) const;

  std::string workspace_root_;
  std::filesystem::path config_root_;
};

}  // namespace picker_studio
