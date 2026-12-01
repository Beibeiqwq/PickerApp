#include <gtest/gtest.h>
#include <picker_interfaces/diagnostic_state.hpp>

using namespace picker_diagnostics;

namespace
{
diagnostic_msgs::msg::DiagnosticArray message(const std::string & name, uint8_t level)
{
  diagnostic_msgs::msg::DiagnosticArray msg;
  Status status;
  status.name = "driver: " + name;
  status.hardware_id = "picker_robot";
  status.level = level;
  msg.status.push_back(status);
  return msg;
}
}

TEST(DiagnosticCache, MergesPublishersAndExpiresEachItemIndependently)
{
  Cache cache;
  const auto start = Clock::now();
  cache.update(message("base/imu/driver", Status::ERROR), start);
  cache.update(message("base/battery/driver", Status::OK), start + std::chrono::seconds(2));
  auto state = cache.snapshot(3.0, false, start + std::chrono::seconds(2));
  ASSERT_EQ(state.size(), 2u);
  EXPECT_EQ(worstLevel(state), Status::ERROR);
  state = cache.snapshot(3.0, false, start + std::chrono::seconds(4));
  EXPECT_EQ(state.at("base/imu/driver").level, Status::STALE);
  EXPECT_EQ(state.at("base/battery/driver").level, Status::OK);
  cache.update(message("base/imu/driver", Status::OK), start + std::chrono::seconds(4));
  EXPECT_EQ(worstLevel(cache.snapshot(3.0, false, start + std::chrono::seconds(4))), Status::OK);
}

TEST(DiagnosticCache, MissingRequiredDiagnosticsCannotBeMaskedByOneHealthySource)
{
  Cache cache;
  cache.update(message("system/resources", Status::OK));
  EXPECT_EQ(worstLevel(cache.snapshot()), Status::STALE);
  auto arm = armStatuses(cache.snapshot());
  EXPECT_EQ(arm.size(), 11u);
  EXPECT_EQ(worstLevel(arm), Status::STALE);
}

TEST(DiagnosticCache, RequiresAllArmJointsAndKeepsObservedCommunicationFailures)
{
  Cache cache;
  for (const auto & name : requiredNames()) {
    if (name.rfind("arm/", 0) == 0) cache.update(message(name, Status::OK));
  }
  EXPECT_EQ(worstLevel(armStatuses(cache.snapshot())), Status::OK);
  cache.update(message("arm/can/can0", Status::ERROR));
  EXPECT_EQ(worstLevel(armStatuses(cache.snapshot())), Status::ERROR);
}
