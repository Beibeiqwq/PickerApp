#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <string>

#include <gtest/gtest.h>
#include <rclcpp/rclcpp.hpp>

#include "picker_studio/ui/ros_adapter.hpp"

namespace
{

TEST(RosAdapter, SpinsOneNodeAndCompletesFuture)
{
  int argc = 0;
  char** argv = nullptr;
  if (!rclcpp::ok()) {
    rclcpp::init(argc, argv);
  }

  auto adapter = std::make_shared<picker_studio::RosAdapter>("picker_studio_adapter_test");
  ASSERT_TRUE(adapter->available());
  ASSERT_NE(adapter->node(), nullptr);
  EXPECT_EQ(std::string(adapter->node()->get_name()), "picker_studio_adapter_test");

  std::promise<void> promise;
  auto future = promise.get_future();
  auto completed = std::make_shared<std::atomic_bool>(false);
  const auto timer =
      adapter->node()->create_wall_timer(std::chrono::milliseconds(10), [&promise, completed]() {
        if (!completed->exchange(true)) {
          promise.set_value();
        }
      });
  EXPECT_TRUE(adapter->waitForFuture(future, std::chrono::seconds(1)));
  (void)timer;
  adapter.reset();
  rclcpp::shutdown();
}

} // namespace
