#include <gtest/gtest.h>

#include "picker_studio/web/web_command_router.hpp"

namespace picker_studio::web_detail
{

TEST(WebCommandRouter, AcceptsKnownCommands)
{
  EXPECT_TRUE(isSupportedWebCommand("cmd_vel"));
  EXPECT_TRUE(isSupportedWebCommand("route_adjust_clearance"));
  EXPECT_TRUE(isSupportedWebCommand("task_config_save"));
  EXPECT_TRUE(isSupportedWebCommand("serialize_map"));
  EXPECT_TRUE(isSupportedWebCommand("relocalize"));
  EXPECT_TRUE(isSupportedWebCommand("static_tf_save"));
}

TEST(WebCommandRouter, RejectsUnknownAndHandshakeMessages)
{
  EXPECT_FALSE(isSupportedWebCommand("ping"));
  EXPECT_FALSE(isSupportedWebCommand("auth"));
  EXPECT_FALSE(isSupportedWebCommand("shell"));
  EXPECT_FALSE(isSupportedWebCommand(""));
}

} // namespace picker_studio::web_detail
