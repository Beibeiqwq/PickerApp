#pragma once

#include <string>

#include "picker_studio/model/warehouse_layout_model.hpp"

namespace picker_studio
{

class WarehouseLayoutCodec
{
public:
  bool loadFromFile(
    const std::string & filepath,
    WarehouseLayout & layout,
    std::string & error) const;

  bool saveToFile(
    const WarehouseLayout & layout,
    const std::string & filepath,
    std::string & error) const;
};

}  // namespace picker_studio
