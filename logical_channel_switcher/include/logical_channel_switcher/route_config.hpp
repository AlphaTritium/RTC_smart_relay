#ifndef LOGICAL_CHANNEL_SWITCHER__ROUTE_CONFIG_HPP_
#define LOGICAL_CHANNEL_SWITCHER__ROUTE_CONFIG_HPP_

#include <map>
#include <string>
#include <vector>

namespace logical_channel_switcher
{

struct TopicRoute
{
  // Stable route name used only for logs and tests.
  std::string name;
  // Runtime ROS type string, for example "geometry_msgs/msg/Twist".
  std::string msg_type;
  // Socket where the behavior tree, planner, or test driver publishes commands.
  std::string input_topic;
  // Map from logical mode name to the downstream slave-facing ROS topic.
  std::map<std::string, std::string> outputs;
  // Per-route queue depth. Zero means use SwitcherConfig::default_qos_depth.
  int qos_depth{0};
  // True keeps unsupported mode traffic quiet; false logs debug hints.
  bool drop_unmatched_modes{true};
};

struct ActionRoute
{
  // Scaffold-only metadata for future action forwarding.
  std::string name;
  std::string action_type;
  std::string source_action;
  std::map<std::string, std::string> targets;
};

struct SwitcherConfig
{
  // Control socket. Currently std_msgs/msg/String.data is intentionally fixed
  // so the fast command data path can remain generic and serialized.
  std::string control_topic;
  std::string control_type;
  std::string control_field;
  // Active mode before the first control message arrives.
  std::string initial_mode;
  // Default queue depth for all subscriptions/publishers unless a route
  // overrides it.
  int default_qos_depth{10};
  // Optional fallback mode. When set, an unknown control mode switches here
  // instead of being accepted as a free-form mode.
  std::string fallback_mode;
  // Reject unknown control modes when true. Keep false while the BT contract is
  // still moving; enable true after integration stabilizes.
  bool reject_unknown_modes{false};
  std::vector<TopicRoute> topics;
  std::vector<ActionRoute> actions;
};

// Load and validate the YAML route file used by the ROS node and by tests.
SwitcherConfig load_config(const std::string & path);

}  // namespace logical_channel_switcher

#endif  // LOGICAL_CHANNEL_SWITCHER__ROUTE_CONFIG_HPP_
