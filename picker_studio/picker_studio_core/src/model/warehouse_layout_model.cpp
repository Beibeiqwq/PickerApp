#include "picker_studio/model/warehouse_layout_model.hpp"

namespace picker_studio
{

void WarehouseLayout::ensurePassagewayCount(const int count)
{
  if (count < 0) {
    return;
  }

  if (static_cast<int>(passageways.size()) < count) {
    auto defaults = makeDefaultPassageways(count - static_cast<int>(passageways.size()));
    for (auto & passageway : defaults) {
      passageway.index = static_cast<int>(passageways.size()) + 1;
      passageways.push_back(passageway);
    }
  } else if (static_cast<int>(passageways.size()) > count) {
    passageways.resize(static_cast<std::size_t>(count));
  }

  for (std::size_t i = 0; i < passageways.size(); ++i) {
    passageways[i].index = static_cast<int>(i + 1);
    normalizePassageway(passageways[i]);
  }

  warehouse.passageway_count = count;
}

void WarehouseLayout::syncPassagewayCount()
{
  ensurePassagewayCount(warehouse.passageway_count);
}

PassagewayModel * WarehouseLayout::findPassageway(const int index)
{
  for (auto & passageway : passageways) {
    if (passageway.index == index) {
      return &passageway;
    }
  }
  return nullptr;
}

const PassagewayModel * WarehouseLayout::findPassageway(const int index) const
{
  for (const auto & passageway : passageways) {
    if (passageway.index == index) {
      return &passageway;
    }
  }
  return nullptr;
}

WarehouseLayout makeDefaultWarehouseLayout()
{
  WarehouseLayout layout;
  layout.warehouse.map_frame = "map";
  layout.warehouse.passageway_count = 1;
  layout.warehouse.passageway_yaw = 0.0;
  layout.ensurePassagewayCount(1);
  return layout;
}

}  // namespace picker_studio
