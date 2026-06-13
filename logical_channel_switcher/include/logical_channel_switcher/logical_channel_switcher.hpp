#ifndef LOGICAL_CHANNEL_SWITCHER__LOGICAL_CHANNEL_SWITCHER_HPP_
#define LOGICAL_CHANNEL_SWITCHER__LOGICAL_CHANNEL_SWITCHER_HPP_

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "rclcpp/generic_publisher.hpp"
#include "rclcpp/generic_subscription.hpp"
#include "rclcpp/node.hpp"
#include "rclcpp/serialized_message.hpp"
#include "std_msgs/msg/string.hpp"

#include "logical_channel_switcher/route_config.hpp"

namespace logical_channel_switcher
{

class LogicalChannelSwitcher : public rclcpp::Node
{
public:
  // Loads YAML once at startup, then builds all configured ROS sockets.
  explicit LogicalChannelSwitcher(const rclcpp::NodeOptions & options = rclcpp::NodeOptions());

private:
  struct TopicRouteRuntime
  {
    // Parsed YAML for this route plus the live ROS endpoints created from it.
    TopicRoute config;
    std::map<std::string, rclcpp::GenericPublisher::SharedPtr> publishers;
    rclcpp::GenericSubscription::SharedPtr subscription;
  };

  // Startup sequence helpers.
  void create_control_subscription();
  void create_topic_routes();
  void log_action_scaffold() const;

  // Runtime callbacks.
  void on_control_message(const std_msgs::msg::String & message);
  void on_routed_message(std::size_t route_index, std::shared_ptr<rclcpp::SerializedMessage> message);

  // Routing-policy helpers.
  rclcpp::QoS qos_for_route(const TopicRoute & route) const;
  bool is_known_mode(const std::string & mode) const;

  SwitcherConfig config_;
  std::string active_mode_;
  std::vector<TopicRouteRuntime> topic_routes_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr control_subscription_;
};

}  // namespace logical_channel_switcher

#endif  // LOGICAL_CHANNEL_SWITCHER__LOGICAL_CHANNEL_SWITCHER_HPP_
