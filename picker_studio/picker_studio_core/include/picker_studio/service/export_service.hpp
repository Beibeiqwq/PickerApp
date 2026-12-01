#pragma once

#include <string>
#include <utility>
#include <vector>

#include "picker_studio/codec/bt_task_table_codec.hpp"
#include "picker_studio/codec/pconfig_private_codec.hpp"
#include "picker_studio/codec/route_graph_geojson_codec.hpp"
#include "picker_studio/codec/warehouse_layout_codec.hpp"
#include "picker_studio/model/warehouse_layout_model.hpp"
#include "picker_studio/service/import_service.hpp"

namespace picker_studio
{

class ExportService
{
public:
  bool saveLayoutFile(
    const WarehouseLayout & layout,
    const std::string & filepath,
    std::string & error,
    const std::vector<std::pair<std::string, std::string>> & deleted_bindings = {}) const;

  bool exportLegacy(
    const WarehouseLayout & layout,
    const ImportPaths & paths,
    std::string & error,
    const std::vector<std::pair<std::string, std::string>> & deleted_bindings = {}) const;

  bool exportRfidRecoveryMap(
    const WarehouseLayout & layout,
    const std::string & filepath,
    std::string & error,
    const std::vector<std::pair<std::string, std::string>> & deleted_bindings = {}) const;

private:
  WarehouseLayoutCodec warehouse_layout_codec_;
  RouteGraphGeoJsonCodec route_graph_codec_;
  BtTaskTableCodec bt_task_codec_;
  PconfigPrivateCodec pconfig_private_codec_;
};

}  // namespace picker_studio
