#include <chrono>
#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>
#include <yaml-cpp/yaml.h>

#include "picker_studio/model/rfid_binding_model.hpp"
#include "picker_studio/codec/bt_task_table_codec.hpp"
#include "picker_studio/service/import_service.hpp"
#include "picker_studio/service/export_service.hpp"

namespace picker_studio
{

namespace
{

std::string tempFile(const std::string & name)
{
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  return (std::filesystem::temp_directory_path() /
    (name + "_" + std::to_string(stamp) + ".yaml")).string();
}

WarehouseLayout makeLayout(const std::string & side)
{
  WarehouseLayout layout;
  layout.warehouse.map_frame = "map";
  layout.warehouse.passageway_yaw = 90.0;

  RouteNodeModel node;
  node.id = 11;
  node.name = "ZoneA";
  node.x = 1.2;
  node.y = 3.4;
  node.passageway_index = 1;
  node.shelf_side = side == "right" ? 2 : 1;
  layout.route_graph.nodes.push_back(node);

  RouteNodeModel end_node;
  end_node.id = 12;
  end_node.x = 1.2;
  end_node.y = 5.4;
  layout.route_graph.nodes.push_back(end_node);

  RouteEdgeModel edge;
  edge.id = 21;
  edge.start_node_id = 11;
  edge.end_node_id = 12;
  layout.route_graph.edges.push_back(edge);

  RfidTagModel tag;
  tag.name = "RFID_A";
  tag.rfid_id = "tag_001";
  tag.side = side;
  tag.x = 1.3;
  tag.y = 3.5;
  tag.route_node_id = 11;
  tag.route_edge_id = 21;
  tag.direction = "reverse";
  layout.rfid_tags.push_back(tag);
  return layout;
}

}  // namespace

TEST(RfidBindingModel, NormalizePayload)
{
  EXPECT_EQ(normalizeRfidPayload("tag_001"), "tag_001");
  EXPECT_EQ(normalizeRfidPayload("epc=ABC123,rssi=-50"), "ABC123");
  EXPECT_EQ(normalizeRfidPayload("ABC123,-50"), "ABC123");
  EXPECT_EQ(normalizeRfidDirection("FORWARD"), "forward");
  EXPECT_EQ(normalizeRfidDirection("invalid"), "auto");
}

TEST(BtTaskTableCodec, LoadsLegacyPickWithInferredEndNode)
{
  BtTaskTableCodec codec;
  BtTaskTableModel model;
  std::string error;
  ASSERT_TRUE(codec.decodeTableString("PICK,Channel2_Left_L2,15,17,2,1,2;", model, error)) << error;
  ASSERT_EQ(model.tasks.size(), 1U);
  EXPECT_EQ(model.tasks.front().start_node_id, 17);
  EXPECT_EQ(model.tasks.front().end_node_id, 17);
  EXPECT_TRUE(model.tasks.front().end_node_id_missing);
  ASSERT_EQ(model.warnings.size(), 1U);
}

TEST(RfidBindingModel, NextNameUsesLargestExistingNumber)
{
  std::vector<RfidTagModel> tags(3);
  tags[0].name = "RFID_2";
  tags[1].name = "RFID13";
  tags[2].name = "custom";
  EXPECT_EQ(nextRfidName(tags), "RFID_14");
}

TEST(RfidRecoveryExport, WritesPositionAndEdgeWithoutYaw)
{
  const std::string file = tempFile("rfid_recovery_export");
  ExportService service;
  std::string error;
  ASSERT_TRUE(service.exportRfidRecoveryMap(makeLayout("right"), file, error)) << error;

  const YAML::Node root = YAML::LoadFile(file);
  const YAML::Node pose = root["rfid_recovery_poses"]["tag_001"]["right"];
  ASSERT_TRUE(pose);
  EXPECT_TRUE(pose["pose_valid"].as<bool>());
  EXPECT_EQ(pose["name"].as<std::string>(), "RFID_A");
  EXPECT_DOUBLE_EQ(pose["x"].as<double>(), 1.2);
  EXPECT_DOUBLE_EQ(pose["y"].as<double>(), 3.4);
  EXPECT_EQ(pose["route_node_id"].as<int>(), 11);
  EXPECT_EQ(pose["edge_id"].as<int>(), 21);
  EXPECT_EQ(pose["direction"].as<std::string>(), "reverse");
  EXPECT_FALSE(pose["yaw"]);
  EXPECT_EQ(pose["source"].as<std::string>(), "warehouse_editor");
  EXPECT_EQ(pose["zone"].as<std::string>(), "ZoneA");
  std::filesystem::remove(file);
}

TEST(RfidRecoveryImport, RestoresNameAndCoordinatesFromRouteNode)
{
  const std::string file = tempFile("rfid_recovery_import");
  const auto layout = makeLayout("right");
  ExportService export_service;
  std::string error;
  ASSERT_TRUE(export_service.exportRfidRecoveryMap(layout, file, error)) << error;

  ImportService import_service;
  std::vector<RfidTagModel> tags;
  ASSERT_TRUE(import_service.loadRfidRecoveryFile(file, layout.route_graph, tags, error)) << error;
  ASSERT_EQ(tags.size(), 1U);
  EXPECT_EQ(tags.front().name, "RFID_A");
  EXPECT_EQ(tags.front().route_node_id, 11);
  EXPECT_DOUBLE_EQ(tags.front().x, 1.2);
  EXPECT_DOUBLE_EQ(tags.front().y, 3.4);
  std::filesystem::remove(file);
}

TEST(RfidRecoveryExport, RejectsMissingEdge)
{
  const std::string file = tempFile("rfid_recovery_invalid_edge");
  auto layout = makeLayout("right");
  layout.rfid_tags.front().route_edge_id = 999;
  ExportService service;
  std::string error;
  EXPECT_FALSE(service.exportRfidRecoveryMap(layout, file, error));
  EXPECT_NE(error.find("路网边"), std::string::npos);
  std::filesystem::remove(file);
}

TEST(RfidRecoveryExport, RemovesStaleWarehouseEditorSide)
{
  const std::string file = tempFile("rfid_recovery_stale");
  ExportService service;
  std::string error;
  ASSERT_TRUE(service.exportRfidRecoveryMap(makeLayout("right"), file, error)) << error;
  ASSERT_TRUE(service.exportRfidRecoveryMap(makeLayout("left"), file, error)) << error;

  const YAML::Node root = YAML::LoadFile(file);
  EXPECT_TRUE(root["rfid_recovery_poses"]["tag_001"]["left"]);
  EXPECT_FALSE(root["rfid_recovery_poses"]["tag_001"]["right"]);
  std::filesystem::remove(file);
}

TEST(RfidRecoveryExport, RemovesExplicitlyDeletedBinding)
{
  const std::string file = tempFile("rfid_recovery_deleted");
  ExportService service;
  std::string error;
  ASSERT_TRUE(service.exportRfidRecoveryMap(makeLayout("right"), file, error)) << error;

  YAML::Node root = YAML::LoadFile(file);
  root["rfid_recovery_poses"]["tag_deleted"]["left"]["source"] = "learned_from_slam";
  root["rfid_recovery_poses"]["tag_deleted"]["left"]["pose_valid"] = true;
  std::ofstream output(file, std::ios::trunc);
  output << root << '\n';
  output.close();

  ASSERT_TRUE(service.exportRfidRecoveryMap(
    makeLayout("right"), file, error, {{"tag_deleted", "left"}})) << error;
  root = YAML::LoadFile(file);
  EXPECT_FALSE(root["rfid_recovery_poses"]["tag_deleted"]["left"]);
  std::filesystem::remove(file);
}

}  // namespace picker_studio
