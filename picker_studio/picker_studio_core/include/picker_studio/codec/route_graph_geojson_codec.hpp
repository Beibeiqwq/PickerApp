#pragma once

#include <string>

#include "picker_studio/model/route_graph_model.hpp"

namespace picker_studio
{

class RouteGraphGeoJsonCodec
{
public:
  bool loadFromFile(
    const std::string & filepath,
    RouteGraphModel & graph,
    std::string & error) const;

  bool saveToFile(
    const RouteGraphModel & graph,
    const std::string & filepath,
    std::string & error) const;
};

}  // namespace picker_studio
