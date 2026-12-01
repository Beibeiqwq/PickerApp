#include "picker_studio/model/bt_task_model.hpp"

#include <algorithm>

namespace picker_studio
{

void BtTaskTableModel::normalizeOrder()
{
  std::sort(tasks.begin(), tasks.end(), [](const BtTaskModel & lhs, const BtTaskModel & rhs) {
    return lhs.order < rhs.order;
  });
  for (std::size_t i = 0; i < tasks.size(); ++i) {
    tasks[i].order = static_cast<int>(i + 1);
  }
}

}  // namespace picker_studio
