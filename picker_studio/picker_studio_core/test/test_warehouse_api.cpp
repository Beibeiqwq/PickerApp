#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <gtest/gtest.h>

#include "picker_studio/codec/bt_task_table_codec.hpp"
#include "picker_studio/codec/route_graph_geojson_codec.hpp"
#include "picker_studio/service/warehouse_api.hpp"

namespace picker_studio
{
namespace
{

namespace fs = std::filesystem;
using Json = nlohmann::json;

fs::path makeWorkspace()
{
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto root = fs::temp_directory_path() / ("picker_warehouse_api_" + std::to_string(stamp));
  fs::create_directories(root / "config/behavior_tree/picker_bt_main");
  fs::create_directories(root / "config/route_planning");

  RouteGraphModel graph;
  RouteNodeModel start;
  start.id = 1;
  start.name = "start";
  graph.nodes.push_back(start);
  RouteNodeModel goal;
  goal.id = 2;
  goal.name = "goal";
  graph.nodes.push_back(goal);
  RouteEdgeModel edge;
  edge.id = 10;
  edge.start_node_id = 1;
  edge.end_node_id = 2;
  graph.edges.push_back(edge);
  std::string error;
  RouteGraphGeoJsonCodec route_codec;
  EXPECT_TRUE(route_codec.saveToFile(
    graph, (root / "config/route_planning/roadnet.geojson").string(), error)) << error;

  BtTaskTableModel tasks;
  BtTaskModel task;
  task.action = "TRANSIT";
  task.waypoint = "goal";
  task.goal_id = 2;
  task.start_node_id = 2;
  task.end_node_id = 2;
  tasks.tasks.push_back(task);
  BtTaskTableCodec task_codec;
  EXPECT_TRUE(task_codec.saveToYaml(
    tasks, (root / "config/behavior_tree/picker_bt_main/task_waypoints.yaml").string(), error)) << error;
  return root;
}

std::string readFile(const fs::path & path)
{
  std::ifstream input(path, std::ios::binary);
  std::ostringstream contents;
  contents << input.rdbuf();
  return contents.str();
}

TEST(WarehouseApi, ReadsAndValidatesTasksAndRoadnet)
{
  const auto root = makeWorkspace();
  WarehouseApi api(root.string());

  const auto tasks = api.handle("GET", "/api/v1/tasks", "");
  ASSERT_EQ(tasks.status, 200) << tasks.body.dump();
  EXPECT_EQ(tasks.body["data"]["tasks"].size(), 1U);
  EXPECT_EQ(tasks.body["data"]["tasks"][0]["waypoint"], "goal");

  const auto roadnet = api.handle("GET", "/api/v1/roadnet", "");
  ASSERT_EQ(roadnet.status, 200);
  EXPECT_EQ(roadnet.body["data"]["nodes"].size(), 2U);
  EXPECT_EQ(roadnet.body["data"]["edges"].size(), 1U);

  const auto validation = api.handle("POST", "/api/v1/validate", "{}");
  EXPECT_EQ(validation.status, 200);
  EXPECT_TRUE(validation.body["success"].get<bool>());
  fs::remove_all(root);
}

TEST(WarehouseApi, SavesWithBackupAndRejectsInvalidTasksWithoutWriting)
{
  const auto root = makeWorkspace();
  const auto task_path = root / "config/behavior_tree/picker_bt_main/task_waypoints.yaml";
  const auto original = readFile(task_path);
  WarehouseApi api(root.string());

  const auto invalid = api.handle("PUT", "/api/v1/tasks",
    R"({"tasks":[{"action":"TRANSIT","waypoint":"missing","goal_id":99}]})");
  EXPECT_EQ(invalid.status, 422) << invalid.body.dump();
  EXPECT_EQ(readFile(task_path), original);

  const auto current = api.handle("GET", "/api/v1/tasks", "");
  const auto saved = api.handle("PUT", "/api/v1/tasks", current.body["data"].dump());
  ASSERT_EQ(saved.status, 200) << saved.body.dump();
  ASSERT_TRUE(saved.body.contains("backup"));
  EXPECT_TRUE(fs::exists(saved.body["backup"].get<std::string>()));
  EXPECT_EQ(saved.body["saved"], task_path.string());
  fs::remove_all(root);
}

TEST(WarehouseApi, ValidatesAndSavesRoadnet)
{
  const auto root = makeWorkspace();
  WarehouseApi api(root.string());
  const auto current = api.handle("GET", "/api/v1/roadnet", "");
  ASSERT_EQ(current.status, 200);

  const auto saved = api.handle("PUT", "/api/v1/roadnet", current.body["data"].dump());
  ASSERT_EQ(saved.status, 200) << saved.body.dump();
  EXPECT_TRUE(fs::exists(saved.body["backup"].get<std::string>()));

  auto invalid_graph = current.body["data"];
  invalid_graph["edges"][0]["end_node_id"] = 99;
  const auto rejected = api.handle("PUT", "/api/v1/roadnet", invalid_graph.dump());
  EXPECT_EQ(rejected.status, 422);
  fs::remove_all(root);
}

}  // namespace
}  // namespace picker_studio
