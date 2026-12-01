#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "picker_studio/codec/route_graph_geojson_codec.hpp"

namespace picker_studio
{

namespace
{

namespace fs = std::filesystem;

TEST(RouteGraphGeoJsonCodecTest, SaveAndLoadPreservesBorrowStageTargetsAndForwardEntryOnly)
{
  RouteGraphModel graph;

  RouteNodeModel node_a;
  node_a.id = 1;
  node_a.name = "A";
  node_a.x = 0.0;
  node_a.y = 0.0;
  node_a.passageway_index = 2;
  node_a.borrow_stage_targets = "1,4";
  graph.nodes.push_back(node_a);

  RouteNodeModel node_b;
  node_b.id = 2;
  node_b.name = "B";
  node_b.x = 2.0;
  node_b.y = 0.0;
  node_b.passageway_index = 4;
  graph.nodes.push_back(node_b);

  RouteEdgeModel edge;
  edge.id = 10;
  edge.start_node_id = 1;
  edge.end_node_id = 2;
  edge.forward_entry_only = true;
  graph.edges.push_back(edge);

  const auto path =
    fs::temp_directory_path() / "picker_studio_route_graph_roundtrip.geojson";

  RouteGraphGeoJsonCodec codec;
  std::string error;
  ASSERT_TRUE(codec.saveToFile(graph, path.string(), error)) << error;

  std::ifstream saved_file(path);
  ASSERT_TRUE(saved_file.good());
  const auto saved_json = nlohmann::json::parse(saved_file);
  const auto & node_properties = saved_json["features"][0]["properties"];
  const auto & node_coordinates = saved_json["features"][0]["geometry"]["coordinates"];
  const auto & edge_properties = saved_json["features"][2]["properties"];
  EXPECT_TRUE(node_properties["id"].is_number_unsigned());
  EXPECT_TRUE(node_coordinates[0].is_number());
  EXPECT_TRUE(node_properties["passageway_index"].is_number_integer());
  EXPECT_TRUE(node_properties["public_node"].is_boolean());
  ASSERT_TRUE(node_properties["metadata"].contains("picker_studio"));
  EXPECT_EQ(node_properties["metadata"]["picker_studio"]["passageway_index"], 2);
  EXPECT_EQ(node_properties["metadata"]["picker_studio"]["borrow_stage_targets"], "1,4");
  EXPECT_FALSE(node_properties["metadata"]["picker_studio"]["public_node"]);
  EXPECT_TRUE(edge_properties["id"].is_number_unsigned());
  EXPECT_TRUE(edge_properties["startid"].is_number_unsigned());
  EXPECT_TRUE(edge_properties["endid"].is_number_unsigned());
  EXPECT_TRUE(edge_properties["forward_entry_only"].is_boolean());
  ASSERT_TRUE(edge_properties["metadata"].contains("picker_studio"));
  EXPECT_TRUE(edge_properties["metadata"]["picker_studio"]["forward_entry_only"]);

  RouteGraphModel reloaded;
  ASSERT_TRUE(codec.loadFromFile(path.string(), reloaded, error)) << error;

  ASSERT_EQ(reloaded.nodes.size(), 2U);
  ASSERT_EQ(reloaded.edges.size(), 1U);
  EXPECT_EQ(reloaded.nodes[0].passageway_index, 2);
  EXPECT_EQ(reloaded.nodes[0].borrow_stage_targets, "1,4");
  EXPECT_TRUE(reloaded.edges[0].forward_entry_only);
}

TEST(RouteGraphGeoJsonCodecTest, EditorSaveKeepsNav2FieldsAndAddsDefaults)
{
  const auto path =
    fs::temp_directory_path() / "picker_studio_nav2_fields.geojson";

  const nlohmann::json input = {
    {"type", "FeatureCollection"},
    {"name", "graph"},
    {"crs", {
      {"type", "name"},
      {"properties", {{"name", "urn:ogc:def:crs:EPSG::3857"}}}
    }},
    {"features", {
      {
        {"type", "Feature"},
        {"geometry", {
          {"type", "Point"},
          {"coordinates", {1.0, 2.0}}
        }},
        {"properties", {
          {"id", 1},
          {"frame", "map"},
          {"metadata", {{"dock", true}}},
          {"operations", {
            {"Wait", {
              {"type", "Wait"},
              {"trigger", 0},
              {"metadata", {{"seconds", 2}}}
            }}
          }}
        }}
      },
      {
        {"type", "Feature"},
        {"geometry", {
          {"type", "Point"},
          {"coordinates", {3.0, 4.0}}
        }},
        {"properties", {
          {"id", 2},
          {"frame", "map"}
        }}
      },
      {
        {"type", "Feature"},
        {"geometry", {
          {"type", "MultiLineString"},
          {"coordinates", {{{1.0, 2.0}, {3.0, 4.0}}}}
        }},
        {"properties", {
          {"id", 7},
          {"startid", 1},
          {"endid", 2},
          {"cost", 3.5},
          {"overridable", false},
          {"metadata", {{"speed_limit", 0.4}}}
        }}
      }
    }}
  };

  {
    std::ofstream output(path);
    ASSERT_TRUE(output.good());
    output << input.dump(4) << '\n';
  }

  RouteGraphGeoJsonCodec codec;
  RouteGraphModel graph;
  std::string error;
  ASSERT_TRUE(codec.loadFromFile(path.string(), graph, error)) << error;
  ASSERT_EQ(graph.nodes.size(), 2U);
  ASSERT_EQ(graph.edges.size(), 1U);

  graph.nodes[0].name = "货架点";
  graph.nodes[0].passageway_index = 8;
  graph.edges[0].forward_entry_only = true;

  RouteNodeModel new_node;
  new_node.id = 3;
  new_node.x = 5.0;
  new_node.y = 6.0;
  graph.nodes.push_back(new_node);

  RouteEdgeModel new_edge;
  new_edge.id = 8;
  new_edge.start_node_id = 2;
  new_edge.end_node_id = 3;
  graph.edges.push_back(new_edge);

  ASSERT_TRUE(codec.saveToFile(graph, path.string(), error)) << error;

  std::ifstream saved_file(path);
  ASSERT_TRUE(saved_file.good());
  const auto saved_json = nlohmann::json::parse(saved_file);

  EXPECT_EQ(saved_json["name"], "graph");
  ASSERT_TRUE(saved_json.contains("crs"));

  const auto & first_node_properties = saved_json["features"][0]["properties"];
  EXPECT_EQ(first_node_properties["frame"], "map");
  EXPECT_TRUE(first_node_properties["metadata"]["dock"]);
  EXPECT_EQ(first_node_properties["operations"]["Wait"]["metadata"]["seconds"], 2);
  EXPECT_EQ(first_node_properties["name"], "货架点");
  EXPECT_EQ(first_node_properties["passageway_index"], 8);

  const auto & existing_edge = saved_json["features"][3];
  EXPECT_EQ(existing_edge["geometry"]["type"], "MultiLineString");
  EXPECT_EQ(existing_edge["properties"]["cost"], 3.5);
  EXPECT_FALSE(existing_edge["properties"]["overridable"]);
  EXPECT_EQ(existing_edge["properties"]["metadata"]["speed_limit"], 0.4);
  EXPECT_TRUE(existing_edge["properties"]["forward_entry_only"]);

  const auto & new_node_properties = saved_json["features"][2]["properties"];
  EXPECT_EQ(new_node_properties["frame"], "map");

  const auto & saved_new_edge = saved_json["features"][4];
  EXPECT_EQ(saved_new_edge["geometry"]["type"], "MultiLineString");
  EXPECT_EQ(saved_new_edge["geometry"]["coordinates"][0][0][0], 3.0);
  EXPECT_EQ(saved_new_edge["geometry"]["coordinates"][0][1][0], 5.0);
  EXPECT_EQ(saved_new_edge["properties"]["cost"], 0.0);
  EXPECT_TRUE(saved_new_edge["properties"]["overridable"]);
}

TEST(RouteGraphGeoJsonCodecTest, LoadRestoresWarehouseFieldsFromNav2MetadataBackup)
{
  const auto path =
    fs::temp_directory_path() / "picker_studio_rviz_roundtrip.geojson";

  const nlohmann::json input = {
    {"type", "FeatureCollection"},
    {"name", "graph"},
    {"features", {
      {
        {"type", "Feature"},
        {"geometry", {
          {"type", "Point"},
          {"coordinates", {0.0, 1.0}}
        }},
        {"properties", {
          {"id", 1},
          {"frame", "map"},
          {"metadata", {
            {"picker_studio", {
              {"name", "补货点"},
              {"passageway_index", 6},
              {"borrow_stage_targets", "2,5"},
              {"public_node", true},
              {"task_action", "pick"},
              {"shelf_side", 2},
              {"layer_index", 3}
            }}
          }}
        }}
      },
      {
        {"type", "Feature"},
        {"geometry", {
          {"type", "Point"},
          {"coordinates", {2.0, 3.0}}
        }},
        {"properties", {
          {"id", 2},
          {"frame", "map"}
        }}
      },
      {
        {"type", "Feature"},
        {"geometry", {
          {"type", "MultiLineString"},
          {"coordinates", {{{0.0, 1.0}, {2.0, 3.0}}}}
        }},
        {"properties", {
          {"id", 3},
          {"startid", 1},
          {"endid", 2},
          {"metadata", {
            {"picker_studio", {
              {"forward_entry_only", true}
            }}
          }}
        }}
      }
    }}
  };

  {
    std::ofstream output(path);
    ASSERT_TRUE(output.good());
    output << input.dump(4) << '\n';
  }

  RouteGraphGeoJsonCodec codec;
  RouteGraphModel graph;
  std::string error;
  ASSERT_TRUE(codec.loadFromFile(path.string(), graph, error)) << error;

  ASSERT_EQ(graph.nodes.size(), 2U);
  ASSERT_EQ(graph.edges.size(), 1U);
  EXPECT_EQ(graph.nodes[0].name, "补货点");
  EXPECT_EQ(graph.nodes[0].passageway_index, 6);
  EXPECT_EQ(graph.nodes[0].borrow_stage_targets, "2,5");
  EXPECT_TRUE(graph.nodes[0].is_public_point);
  EXPECT_EQ(graph.nodes[0].task_action, "pick");
  EXPECT_EQ(graph.nodes[0].shelf_side, 2);
  EXPECT_EQ(graph.nodes[0].layer_index, 3);
  EXPECT_TRUE(graph.edges[0].forward_entry_only);
}

}  // namespace

}  // namespace picker_studio
