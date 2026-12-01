#pragma once

#include <string>
#include <vector>

#include "picker_studio/model/control_center_model.hpp"

namespace picker_studio
{

class ControlCenterCatalogLoader
{
public:
  explicit ControlCenterCatalogLoader(std::string workspace_root);

  bool load(const std::string & filepath, ControlCenterCatalog & catalog, std::string & error) const;
  bool save(const std::string & filepath, const ControlCenterCatalog & catalog, std::string & error) const;
  bool scanWorkspace(ControlCenterCatalog & catalog, std::string & error) const;
  std::vector<std::string> validateCoverage(const ControlCenterCatalog & catalog) const;
  static std::string defaultWorkspaceRoot();

private:
  std::string workspace_root_;
};

}  // namespace picker_studio
