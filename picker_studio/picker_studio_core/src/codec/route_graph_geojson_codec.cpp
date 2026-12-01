#include "picker_studio/codec/route_graph_geojson_codec.hpp"

#include <algorithm>
#include <fstream>
#include <utility>

#include <nlohmann/json.hpp>

namespace picker_studio
{

namespace
{

using Json = nlohmann::json;

constexpr char kDefaultCrsName[] = "urn:ogc:def:crs:EPSG::3857";
constexpr char kWarehouseMetadataKey[] = "picker_studio";

Json makeDefaultCrs()
{
  return Json{
    {"type", "name"},
    {"properties", Json{{"name", kDefaultCrsName}}}
  };
}

bool parsePointCoordinate(const Json & coordinates, double & x, double & y)
{
  if (!coordinates.is_array() || coordinates.size() < 2U ||
    !coordinates[0].is_number() || !coordinates[1].is_number())
  {
    return false;
  }
  x = coordinates[0].get<double>();
  y = coordinates[1].get<double>();
  return true;
}

template<typename T>
T jsonValueOr(const Json & object, const char * key, const T & default_value)
{
  if (!object.is_object() || !object.contains(key)) {
    return default_value;
  }
  try {
    return object.at(key).get<T>();
  } catch (const std::exception &) {
    return default_value;
  }
}

uint16_t jsonIdOrZero(const Json & object, const char * key)
{
  const auto value = jsonValueOr<int>(object, key, 0);
  return static_cast<uint16_t>(value);
}

const Json & warehouseMetadataOrEmpty(const Json & properties)
{
  static const Json kEmpty = Json::object();
  if (!properties.is_object()) {
    return kEmpty;
  }
  const auto metadata_it = properties.find("metadata");
  if (metadata_it == properties.end() || !metadata_it->is_object()) {
    return kEmpty;
  }
  const auto warehouse_it = metadata_it->find(kWarehouseMetadataKey);
  if (warehouse_it == metadata_it->end() || !warehouse_it->is_object()) {
    return kEmpty;
  }
  return *warehouse_it;
}

template<typename T>
T warehouseValueOr(
  const Json & properties,
  const char * key,
  const T & default_value)
{
  const auto & warehouse_metadata = warehouseMetadataOrEmpty(properties);
  return jsonValueOr<T>(warehouse_metadata, key, default_value);
}

template<typename T>
T propertyThenWarehouseValueOr(
  const Json & properties,
  const char * key,
  const T & default_value)
{
  return jsonValueOr<T>(properties, key, warehouseValueOr<T>(properties, key, default_value));
}

Json & ensureWarehouseMetadata(Json & properties)
{
  if (!properties.is_object()) {
    properties = Json::object();
  }
  auto & metadata = properties["metadata"];
  if (!metadata.is_object()) {
    metadata = Json::object();
  }
  auto & warehouse_metadata = metadata[kWarehouseMetadataKey];
  if (!warehouse_metadata.is_object()) {
    warehouse_metadata = Json::object();
  }
  return warehouse_metadata;
}

Json nodeGeometry(const RouteNodeModel & node)
{
  return Json{
    {"type", "Point"},
    {"coordinates", Json::array({node.x, node.y})}
  };
}

Json edgeCoordinates(
  const RouteEdgeModel & edge,
  const RouteGraphModel & graph,
  const bool multi_line)
{
  const auto * start = graph.findNodeById(edge.start_node_id);
  const auto * end = graph.findNodeById(edge.end_node_id);
  if (!start || !end) {
    return Json::array();
  }

  Json line = Json::array({
    Json::array({start->x, start->y}),
    Json::array({end->x, end->y})
  });

  if (multi_line) {
    return Json::array({std::move(line)});
  }
  return line;
}

std::string normalizedEdgeGeometryType(const std::string & geometry_type)
{
  if (geometry_type == "LineString" || geometry_type == "MultiLineString") {
    return geometry_type;
  }
  return "MultiLineString";
}

}  // namespace

bool RouteGraphGeoJsonCodec::loadFromFile(
  const std::string & filepath,
  RouteGraphModel & graph,
  std::string & error) const
{
  try {
    std::ifstream input(filepath);
    if (!input) {
      error = "无法打开 GeoJSON 文件用于读取：" + filepath;
      return false;
    }

    Json root = Json::parse(input);
    graph = RouteGraphModel{};
    graph.geojson_root = root;

    const auto features_it = root.find("features");
    if (features_it == root.end() || !features_it->is_array()) {
      return true;
    }

    for (const auto & feature : *features_it) {
      const auto geometry = feature.value("geometry", Json::object());
      const auto geometry_type = jsonValueOr<std::string>(geometry, "type", "");
      const auto properties = feature.value("properties", Json::object());

      if (geometry_type == "Point") {
        RouteNodeModel node;
        node.geojson_properties = properties.is_object() ? properties : Json::object();
        node.id = jsonIdOrZero(properties, "id");
        node.name = jsonValueOr<std::string>(properties, "name", "");
        node.x = 0.0;
        node.y = 0.0;
        if (!parsePointCoordinate(geometry.value("coordinates", Json::array()), node.x, node.y)) {
          continue;
        }
        node.passageway_index = propertyThenWarehouseValueOr<int>(properties, "passageway_index", 0);
        node.is_public_point =
          jsonValueOr<bool>(
          properties,
          "public_node",
          jsonValueOr<bool>(
            properties,
            "is_public_point",
            warehouseValueOr<bool>(properties, "public_node", false)));
        node.borrow_stage_targets =
          propertyThenWarehouseValueOr<std::string>(properties, "borrow_stage_targets", "");
        node.task_action = propertyThenWarehouseValueOr<std::string>(properties, "task_action", "");
        node.shelf_side = propertyThenWarehouseValueOr<int>(properties, "shelf_side", 0);
        node.layer_index = propertyThenWarehouseValueOr<int>(properties, "layer_index", 0);
        if (node.name.empty()) {
          node.name = warehouseValueOr<std::string>(properties, "name", "");
        }
        graph.nodes.push_back(node);
        continue;
      }

      if (geometry_type == "LineString" || geometry_type == "MultiLineString") {
        RouteEdgeModel edge;
        edge.geojson_geometry_type = geometry_type;
        edge.geojson_properties = properties.is_object() ? properties : Json::object();
        edge.id = jsonIdOrZero(properties, "id");
        edge.start_node_id = jsonIdOrZero(properties, "startid");
        edge.end_node_id = jsonIdOrZero(properties, "endid");
        edge.forward_entry_only =
          propertyThenWarehouseValueOr<bool>(properties, "forward_entry_only", false);
        graph.edges.push_back(edge);
      }
    }

    std::sort(graph.nodes.begin(), graph.nodes.end(), [](const RouteNodeModel & lhs, const RouteNodeModel & rhs) {
      return lhs.id < rhs.id;
    });
    std::sort(graph.edges.begin(), graph.edges.end(), [](const RouteEdgeModel & lhs, const RouteEdgeModel & rhs) {
      return lhs.id < rhs.id;
    });
    return true;
  } catch (const std::exception & ex) {
    error = std::string("加载 GeoJSON 路网失败：") + ex.what();
    return false;
  }
}

bool RouteGraphGeoJsonCodec::saveToFile(
  const RouteGraphModel & graph,
  const std::string & filepath,
  std::string & error) const
{
  try {
    Json root = graph.geojson_root.is_object() ? graph.geojson_root : Json::object();
    root["type"] = jsonValueOr<std::string>(root, "type", "FeatureCollection");
    root["name"] = jsonValueOr<std::string>(root, "name", "graph");
    if (!root.contains("crs")) {
      root["crs"] = makeDefaultCrs();
    }
    root["features"] = Json::array();

    std::vector<RouteNodeModel> nodes = graph.nodes;
    std::sort(nodes.begin(), nodes.end(), [](const RouteNodeModel & lhs, const RouteNodeModel & rhs) {
      return lhs.id < rhs.id;
    });
    for (const auto & node : nodes) {
      Json feature;
      feature["type"] = "Feature";
      feature["geometry"] = nodeGeometry(node);

      Json properties = node.geojson_properties.is_object() ? node.geojson_properties : Json::object();
      if (!properties.contains("frame")) {
        properties["frame"] = "map";
      }
      properties["id"] = node.id;
      properties["name"] = node.name;
      properties["area_type"] = node.is_public_point ? "public" : "passageway";
      properties["passageway_index"] = node.passageway_index;
      properties["public_node"] = node.is_public_point;
      properties["borrow_stage_targets"] = node.borrow_stage_targets;
      properties["task_action"] = node.task_action;
      properties["shelf_side"] = node.shelf_side;
      properties["layer_index"] = node.layer_index;
      Json & warehouse_metadata = ensureWarehouseMetadata(properties);
      warehouse_metadata["name"] = node.name;
      warehouse_metadata["passageway_index"] = node.passageway_index;
      warehouse_metadata["public_node"] = node.is_public_point;
      warehouse_metadata["borrow_stage_targets"] = node.borrow_stage_targets;
      warehouse_metadata["task_action"] = node.task_action;
      warehouse_metadata["shelf_side"] = node.shelf_side;
      warehouse_metadata["layer_index"] = node.layer_index;
      feature["properties"] = std::move(properties);
      root["features"].push_back(std::move(feature));
    }

    std::vector<RouteEdgeModel> edges = graph.edges;
    std::sort(edges.begin(), edges.end(), [](const RouteEdgeModel & lhs, const RouteEdgeModel & rhs) {
      return lhs.id < rhs.id;
    });
    for (const auto & edge : edges) {
      const auto * start = graph.findNodeById(edge.start_node_id);
      const auto * end = graph.findNodeById(edge.end_node_id);
      if (!start || !end) {
        continue;
      }

      const auto geometry_type = normalizedEdgeGeometryType(edge.geojson_geometry_type);
      const bool is_multi_line = geometry_type == "MultiLineString";
      Json feature;
      feature["type"] = "Feature";
      feature["geometry"] = {
        {"type", geometry_type},
        {"coordinates", edgeCoordinates(edge, graph, is_multi_line)}
      };

      Json properties = edge.geojson_properties.is_object() ? edge.geojson_properties : Json::object();
      properties["id"] = edge.id;
      properties["startid"] = edge.start_node_id;
      properties["endid"] = edge.end_node_id;
      if (!properties.contains("cost")) {
        properties["cost"] = 0.0;
      }
      if (!properties.contains("overridable")) {
        properties["overridable"] = true;
      }
      properties["forward_entry_only"] = edge.forward_entry_only;
      Json & warehouse_metadata = ensureWarehouseMetadata(properties);
      warehouse_metadata["forward_entry_only"] = edge.forward_entry_only;
      feature["properties"] = std::move(properties);
      root["features"].push_back(std::move(feature));
    }

    std::ofstream output(filepath, std::ios::out | std::ios::trunc);
    if (!output) {
      error = "无法打开 GeoJSON 文件用于写入：" + filepath;
      return false;
    }
    output << root.dump(4) << '\n';
    return true;
  } catch (const std::exception & ex) {
    error = std::string("保存 GeoJSON 路网失败：") + ex.what();
    return false;
  }
}

}  // namespace picker_studio
