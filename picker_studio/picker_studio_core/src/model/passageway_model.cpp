#include "picker_studio/model/passageway_model.hpp"

#include <algorithm>

namespace picker_studio
{

void normalizePassageway(PassagewayModel & passageway)
{
  passageway.width = std::max(0, passageway.width);

  auto normalize_shelf = [](ShelfModel & shelf) {
      if (!shelf.enabled) {
        shelf.layer_count = 0;
      }
      shelf.layer_count = std::clamp(shelf.layer_count, 0, 3);
      for (int i = shelf.layer_count; i < 3; ++i) {
        shelf.layer_heights[static_cast<std::size_t>(i)] = 0;
        shelf.food_trough_heights[static_cast<std::size_t>(i)] = 0;
        shelf.near_depths[static_cast<std::size_t>(i)] = 0;
      }
    };

  normalize_shelf(passageway.left_shelf);
  normalize_shelf(passageway.right_shelf);
}

std::vector<PassagewayModel> makeDefaultPassageways(int count)
{
  std::vector<PassagewayModel> passageways;
  count = std::max(0, count);
  passageways.reserve(static_cast<std::size_t>(count));
  for (int i = 0; i < count; ++i) {
    PassagewayModel passageway;
    passageway.index = i + 1;
    passageway.width = 1000;
    passageway.left_shelf.enabled = true;
    passageway.left_shelf.layer_count = 3;
    passageway.left_shelf.layer_heights = {{370, 770, 1170}};
    passageway.left_shelf.food_trough_heights = {{370, 0, 0}};
    passageway.right_shelf.enabled = true;
    passageway.right_shelf.layer_count = 3;
    passageway.right_shelf.layer_heights = {{370, 770, 1170}};
    passageway.right_shelf.food_trough_heights = {{370, 0, 0}};
    passageways.push_back(passageway);
  }
  return passageways;
}

}  // namespace picker_studio
