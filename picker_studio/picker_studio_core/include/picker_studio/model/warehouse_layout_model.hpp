#pragma once

#include <string>
#include <vector>

#include "picker_studio/model/bt_task_model.hpp"
#include "picker_studio/model/passageway_model.hpp"
#include "picker_studio/model/rfid_binding_model.hpp"
#include "picker_studio/model/route_graph_model.hpp"

namespace picker_studio
{

struct WarehouseMetadata
{
  std::string map_frame{"map"};
  int passageway_count{1};
  double passageway_yaw{0.0};
};

class WarehouseLayout
{
public:
  WarehouseMetadata warehouse;
  std::vector<PassagewayModel> passageways;
  RouteGraphModel route_graph;
  BtTaskTableModel bt_task_table;
  std::vector<RfidTagModel> rfid_tags;

  void ensurePassagewayCount(int count);
  void syncPassagewayCount();
  PassagewayModel * findPassageway(int index);
  const PassagewayModel * findPassageway(int index) const;
};

WarehouseLayout makeDefaultWarehouseLayout();

}  // namespace picker_studio
