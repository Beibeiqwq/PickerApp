#pragma once

#include "picker_studio/model/warehouse_layout_model.hpp"

namespace picker_studio
{

class BtTaskGenerationService
{
public:
  BtTaskTableModel generate(const WarehouseLayout & layout) const;
};

}  // namespace picker_studio
