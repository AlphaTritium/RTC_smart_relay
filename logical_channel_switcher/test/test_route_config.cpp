#include <stdexcept>
#include <string>

#include "gtest/gtest.h"

#include "logical_channel_switcher/route_config.hpp"

TEST(RouteConfig, LoadsSampleRoutes)
{
  const auto config = logical_channel_switcher::load_config(
    std::string(LOGICAL_CHANNEL_SWITCHER_SOURCE_DIR) + "/config/channel_routes.yaml");

  EXPECT_EQ(config.control_topic, "/placement/channel_state");
  EXPECT_EQ(config.initial_mode, "track");
  EXPECT_EQ(config.default_qos_depth, 10);
  EXPECT_EQ(config.fallback_mode, "track");
  EXPECT_FALSE(config.reject_unknown_modes);
  ASSERT_EQ(config.control_inputs.size(), 2U);
  EXPECT_EQ(config.control_inputs[0].name, "task_state");
  EXPECT_EQ(config.control_inputs[1].topic, "/placement/safety_state");
  ASSERT_EQ(config.mode_rules.size(), 4U);
  EXPECT_EQ(config.mode_rules[0].mode, "stop");
  EXPECT_EQ(config.mode_rules[1].when.at("safety_state"), "ok");
  ASSERT_EQ(config.topics.size(), 2U);
  EXPECT_EQ(config.topics[0].name, "slave_motion_command");
  EXPECT_EQ(config.topics[1].qos_depth, 3);
  EXPECT_EQ(config.topics[0].outputs.at("track"), "/cmd_vel");
  EXPECT_EQ(config.topics[0].outputs.at("stop"), "/slave_stop_cmd_vel");
  ASSERT_EQ(config.actions.size(), 1U);
  EXPECT_EQ(config.actions[0].targets.at("place"), "/slave_placement_sequence");
}

TEST(RouteConfig, RejectsMissingRequiredFields)
{
  EXPECT_THROW(
    logical_channel_switcher::load_config(
      std::string(LOGICAL_CHANNEL_SWITCHER_SOURCE_DIR) +
        "/test/fixtures/missing_control_topic.yaml"),
    std::runtime_error);
}
