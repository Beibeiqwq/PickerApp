#include "static_tf_config.hpp"

#include <fstream>
#include <limits>
#include <unistd.h>

#include <gtest/gtest.h>

namespace picker_studio::web_detail
{
namespace
{

class StaticTfConfigTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    directory_ = std::filesystem::temp_directory_path() /
      ("picker_static_tf_test_" + std::to_string(static_cast<long long>(::getpid())));
    std::filesystem::remove_all(directory_);
    std::filesystem::create_directories(directory_);
  }

  void TearDown() override { std::filesystem::remove_all(directory_); }

  Json validJson() const { return staticTfConfigJson(defaultStaticTfConfig()); }

  std::filesystem::path directory_;
};

TEST_F(StaticTfConfigTest, AcceptsDefaultConfig)
{
  StaticTfConfig output;
  std::string error;
  EXPECT_TRUE(validateStaticTfJson(validJson(), output, error)) << error;
  EXPECT_DOUBLE_EQ(output.imu.z, 0.322);
  EXPECT_DOUBLE_EQ(output.lidar.roll_deg, 180.0);
}

TEST_F(StaticTfConfigTest, RejectsMissingSensorAndUnknownSensor)
{
  auto value = validJson();
  value.erase("imu");
  StaticTfConfig output;
  std::string error;
  EXPECT_FALSE(validateStaticTfJson(value, output, error));
  EXPECT_NE(error.find("imu"), std::string::npos);

  value = validJson();
  value["camera"] = value["imu"];
  EXPECT_FALSE(validateStaticTfJson(value, output, error));
  EXPECT_NE(error.find("camera"), std::string::npos);
}

TEST_F(StaticTfConfigTest, RejectsInvalidFramesAndNumbers)
{
  auto value = validJson();
  value["imu"]["child_frame"] = "camera_link";
  StaticTfConfig output;
  std::string error;
  EXPECT_FALSE(validateStaticTfJson(value, output, error));
  EXPECT_NE(error.find("child_frame"), std::string::npos);

  value = validJson();
  value["imu"]["x"] = std::numeric_limits<double>::quiet_NaN();
  EXPECT_FALSE(validateStaticTfJson(value, output, error));
  EXPECT_NE(error.find("有限"), std::string::npos);

  value = validJson();
  value["lidar"]["yaw_deg"] = std::numeric_limits<double>::infinity();
  EXPECT_FALSE(validateStaticTfJson(value, output, error));
}

TEST_F(StaticTfConfigTest, RejectsOutOfRangeAndMissingFields)
{
  auto value = validJson();
  value["imu"]["z"] = 10.01;
  StaticTfConfig output;
  std::string error;
  EXPECT_FALSE(validateStaticTfJson(value, output, error));
  EXPECT_NE(error.find("z"), std::string::npos);

  value = validJson();
  value["lidar"].erase("roll_deg");
  EXPECT_FALSE(validateStaticTfJson(value, output, error));
  EXPECT_NE(error.find("roll_deg"), std::string::npos);

  value = validJson();
  value["imu"]["extra"] = 1.0;
  EXPECT_FALSE(validateStaticTfJson(value, output, error));
  EXPECT_NE(error.find("extra"), std::string::npos);
}

TEST_F(StaticTfConfigTest, SavesAndLoadsYamlAtomically)
{
  const auto path = directory_ / "picker_launch/static_tf.yaml";
  auto config = defaultStaticTfConfig();
  config.imu.x = 1.25;
  config.lidar.roll_deg = -90.0;
  std::string error;
  ASSERT_TRUE(saveStaticTfConfigAtomic(path, config, error)) << error;
  StaticTfConfig loaded;
  ASSERT_TRUE(loadStaticTfConfig(path, loaded, error)) << error;
  EXPECT_DOUBLE_EQ(loaded.imu.x, 1.25);
  EXPECT_DOUBLE_EQ(loaded.lidar.roll_deg, -90.0);
  std::ifstream stream(path);
  const std::string content((std::istreambuf_iterator<char>(stream)), {});
  EXPECT_NE(content.find("parent_frame: base_link"), std::string::npos);
  EXPECT_EQ(std::filesystem::exists(path.string() + ".tmp." +
    std::to_string(static_cast<long long>(::getpid()))), false);
}

TEST_F(StaticTfConfigTest, FailedSaveLeavesExistingFileUntouched)
{
  const auto path = directory_ / "static_tf.yaml";
  {
    std::ofstream stream(path);
    stream << "original";
  }
  std::string error;
  const auto invalid_path = path / "child.yaml";
  EXPECT_FALSE(saveStaticTfConfigAtomic(invalid_path, defaultStaticTfConfig(), error));
  std::ifstream stream(path);
  std::string content;
  stream >> content;
  EXPECT_EQ(content, "original");
}

}  // namespace
}  // namespace picker_studio::web_detail
