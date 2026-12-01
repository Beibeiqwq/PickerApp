#pragma once

#include <string>
#include <vector>

namespace picker_studio
{

struct RfidTagModel
{
  std::string name;
  std::string rfid_id;
  std::string side{"left"};
  double x{0.0};
  double y{0.0};
  int route_node_id{-1};
  int route_edge_id{-1};
  std::string direction{"auto"};
  int passageway_index{0};
};

std::vector<RfidTagModel> makeDefaultRfidTags();

std::string normalizeRfidSide(const std::string & side);

std::string defaultRfidSideForShelfSide(int shelf_side);

std::string normalizeRfidDirection(const std::string & direction);

bool isValidRfidDirection(const std::string & direction);

std::string normalizeRfidPayload(const std::string & payload);

std::string nextRfidName(const std::vector<RfidTagModel> & tags);

}  // namespace picker_studio
