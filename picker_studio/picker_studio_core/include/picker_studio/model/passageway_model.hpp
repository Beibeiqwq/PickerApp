#pragma once

#include <array>
#include <vector>

namespace picker_studio
{

struct ShelfModel
{
  bool enabled{false};
  int layer_count{0};
  std::array<int, 3> layer_heights{{0, 0, 0}};
  std::array<int, 3> food_trough_heights{{0, 0, 0}};
  std::array<int, 3> near_depths{{0, 0, 0}};
};

struct PassagewayModel
{
  int index{1};
  int width{1000};
  ShelfModel left_shelf;
  ShelfModel right_shelf;
};

std::vector<PassagewayModel> makeDefaultPassageways(int count);
void normalizePassageway(PassagewayModel & passageway);

}  // namespace picker_studio
