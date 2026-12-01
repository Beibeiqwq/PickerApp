#include "ros_log_buffer.hpp"

#include <gtest/gtest.h>

namespace picker_studio::web_detail
{

TEST(RosLogBuffer, BatchesAllLogs)
{
  RosLogBuffer buffer;
  rcl_interfaces::msg::Log log;
  log.level = rcl_interfaces::msg::Log::WARN;
  log.name = "/picker_controller";
  log.msg = "warning";
  for (int i = 0; i < 60; ++i) buffer.append(log);

  const auto first = buffer.since(0);
  ASSERT_TRUE(first.should_send);
  EXPECT_FALSE(first.message.value("reset", true));
  EXPECT_EQ(first.message.at("entries").size(), 50U);
  EXPECT_LE(first.message.dump().size(), RosLogBuffer::kBatchBytes);

  const auto second = buffer.since(first.next_sequence);
  ASSERT_TRUE(second.should_send);
  EXPECT_EQ(second.message.at("entries").size(), 10U);
  EXPECT_EQ(second.next_sequence, 60U);
  EXPECT_FALSE(buffer.since(second.next_sequence).should_send);
}

TEST(RosLogBuffer, ResetsWhenCursorFallsBehindCache)
{
  RosLogBuffer buffer;
  rcl_interfaces::msg::Log log;
  log.level = rcl_interfaces::msg::Log::ERROR;
  log.name = "/picker_controller";
  log.msg = "error";
  for (size_t i = 0; i < RosLogBuffer::kMaxEntries + 50U; ++i) buffer.append(log);

  EXPECT_EQ(buffer.size(), RosLogBuffer::kMaxEntries);
  const auto initial = buffer.since(0);
  ASSERT_TRUE(initial.should_send);
  EXPECT_FALSE(initial.message.value("reset", true));
  EXPECT_EQ(initial.message.at("entries").front().value("sequence", 0U), 51U);

  const auto reset = buffer.since(1);
  ASSERT_TRUE(reset.should_send);
  EXPECT_TRUE(reset.message.value("reset", false));
  EXPECT_EQ(reset.message.value("dropped_count", 0U), 49U);
  EXPECT_TRUE(reset.message.at("entries").empty());
  EXPECT_EQ(reset.next_sequence, 50U);

  const auto resumed = buffer.since(reset.next_sequence);
  ASSERT_TRUE(resumed.should_send);
  EXPECT_FALSE(resumed.message.value("reset", true));
  EXPECT_EQ(resumed.message.at("entries").front().value("sequence", 0U), 51U);
}

TEST(RosLogBuffer, BoundsLargeMessages)
{
  RosLogBuffer buffer;
  rcl_interfaces::msg::Log log;
  log.level = rcl_interfaces::msg::Log::INFO;
  log.name = "/large_logger";
  log.msg.assign(100000, 'x');
  buffer.append(log);

  const auto batch = buffer.since(0);
  ASSERT_TRUE(batch.should_send);
  EXPECT_LE(batch.message.dump().size(), RosLogBuffer::kBatchBytes);
  EXPECT_EQ(batch.message.at("entries").front().at("message").get<std::string>().size(), 8192U);
}

}  // namespace picker_studio::web_detail
