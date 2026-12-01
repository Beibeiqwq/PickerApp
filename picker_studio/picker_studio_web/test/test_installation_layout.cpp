#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <ament_index_cpp/get_package_share_directory.hpp>
#include <gtest/gtest.h>

namespace
{

std::string readFile(const std::filesystem::path & path)
{
  std::ifstream input(path);
  std::ostringstream contents;
  contents << input.rdbuf();
  return contents.str();
}

TEST(InstallationLayout, InstallsLaunchAndServiceEntryPoints)
{
  const auto share =
      std::filesystem::path(ament_index_cpp::get_package_share_directory("picker_studio_web"));
  const auto page = share / "web/index.html";
  const auto ros_logs = share / "web/ros_logs.js";
  const auto robot_monitor = share / "web/robot_monitor.js";
  const auto service = share / "systemd/picker-web-console.service";
  const auto safety_service = share / "systemd/picker-safety.service";
  const auto tls_service = share / "systemd/picker-web-tls-proxy.service";
  const auto proxy = share / "systemd/picker_tls_proxy.py";
  ASSERT_TRUE(std::filesystem::is_regular_file(page));
  ASSERT_TRUE(std::filesystem::is_regular_file(ros_logs));
  ASSERT_TRUE(std::filesystem::is_regular_file(robot_monitor));
  ASSERT_TRUE(std::filesystem::is_regular_file(service));
  ASSERT_TRUE(std::filesystem::is_regular_file(safety_service));
  ASSERT_TRUE(std::filesystem::is_regular_file(tls_service));
  ASSERT_TRUE(std::filesystem::is_regular_file(proxy));

  EXPECT_NE(readFile(page).find("src=\"ros_logs.js\""), std::string::npos);
  EXPECT_NE(readFile(page).find("src=\"robot_monitor.js?v="), std::string::npos);

  const auto service_text = readFile(service);
  EXPECT_NE(service_text.find("PICKER_WS"), std::string::npos);
  EXPECT_NE(service_text.find("PICKER_WEB_TOKEN_FILE"), std::string::npos);
  EXPECT_NE(service_text.find("Requires=picker-safety.service"), std::string::npos);
  EXPECT_NE(service_text.find("ros2 run picker_studio_web picker_web_console_node"),
            std::string::npos);
  EXPECT_EQ(service_text.find("/root/work/code"), std::string::npos);

  const auto safety_text = readFile(safety_service);
  EXPECT_NE(safety_text.find("picker_safety.launch.py"), std::string::npos);
  EXPECT_NE(safety_text.find("PICKER_WS"), std::string::npos);
  EXPECT_EQ(safety_text.find("/root/work/code"), std::string::npos);

  const auto tls_text = readFile(tls_service);
  EXPECT_NE(tls_text.find("PICKER_TLS_CERT_FILE"), std::string::npos);
  EXPECT_NE(tls_text.find("picker_tls_proxy.py"), std::string::npos);
  EXPECT_EQ(tls_text.find("/root/work/code"), std::string::npos);
}

} // namespace
