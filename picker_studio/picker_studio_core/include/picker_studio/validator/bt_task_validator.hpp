#pragma once

#include <string>
#include <vector>

#include "picker_studio/model/warehouse_layout_model.hpp"

namespace picker_studio
{

class BtTaskValidator
{
public:
  std::vector<std::string> validate(const WarehouseLayout & layout) const;
};

}  // namespace picker_studio
