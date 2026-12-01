#pragma once

#include <cstdint>
#include <vector>
#include <string>

namespace picker_studio
{

struct BtTaskModel
{
  bool enabled{true};
  int order{0};
  std::string action{"TRANSIT"};
  std::string waypoint;
  int16_t goal_id{0};
  int16_t start_node_id{0};
  int16_t end_node_id{0};
  int passageway_index{0};
  int shelf_side{0};
  int layer_index{0};
  bool end_node_id_missing{false};
};

class BtTaskTableModel
{
public:
  std::vector<BtTaskModel> tasks;
  std::vector<std::string> warnings;

  void normalizeOrder();
};

}  // namespace picker_studio
