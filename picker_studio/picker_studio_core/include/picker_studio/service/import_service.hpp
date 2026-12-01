#pragma once

#include <string>
#include <vector>

#include "picker_studio/codec/bt_task_table_codec.hpp"
#include "picker_studio/codec/pconfig_private_codec.hpp"
#include "picker_studio/codec/route_graph_geojson_codec.hpp"
#include "picker_studio/codec/warehouse_layout_codec.hpp"
#include "picker_studio/model/warehouse_layout_model.hpp"
#include "picker_studio/service/bt_task_generation_service.hpp"

namespace picker_studio
{

struct ImportPaths
{
  std::string warehouse_layout_file;
  std::string roadnet_file;
  std::string bt_task_yaml_file;
  std::string pconfig_private_file;
  std::string rfid_recovery_file;
};

class ImportService
{
public:
  bool loadLayoutFile(
    const std::string & filepath,
    WarehouseLayout & layout,
    std::string & error) const;

  bool importLegacy(
    const ImportPaths & paths,
    WarehouseLayout & layout,
    std::string & error) const;

  bool loadRfidRecoveryFile(
    const std::string & filepath,
    const RouteGraphModel & route_graph,
    std::vector<RfidTagModel> & tags,
    std::string & error) const;

private:
  WarehouseLayoutCodec warehouse_layout_codec_;
  RouteGraphGeoJsonCodec route_graph_codec_;
  BtTaskTableCodec bt_task_codec_;
  PconfigPrivateCodec pconfig_private_codec_;
  BtTaskGenerationService bt_task_generation_service_;
};

}  // namespace picker_studio
