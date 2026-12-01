#pragma once

#include <string>
#include <vector>

#include "picker_studio/model/warehouse_layout_model.hpp"
#include "picker_studio/validator/bt_task_validator.hpp"
#include "picker_studio/validator/rfid_binding_validator.hpp"

namespace picker_studio
{

class WarehouseLayoutValidator
{
public:
  std::vector<std::string> validate(const WarehouseLayout & layout) const;

private:
  BtTaskValidator bt_task_validator_;
  RfidBindingValidator rfid_binding_validator_;
};

}  // namespace picker_studio
