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
  // 启动时加载 YAML，并创建所有 ROS 输入/输出口。
  explicit LogicalChannelSwitcher(const rclcpp::NodeOptions & options = rclcpp::NodeOptions());

private:
  struct TopicRouteRuntime
  {
    // 单条路由的配置和运行时 ROS 端点。
    TopicRoute config;
    std::map<std::string, rclcpp::GenericPublisher::SharedPtr> publishers;
    rclcpp::GenericSubscription::SharedPtr subscription;
  };

  struct ControlInputRuntime
  {
    ControlInput config;
    rclcpp::Subscription<std_msgs::msg::String>::SharedPtr subscription;
  };

  // 启动流程。
  void create_control_subscriptions();
  void create_topic_routes();
  void log_action_scaffold() const;

  // 运行时回调。
  void on_control_message(const std::string & input_name, const std_msgs::msg::String & message);
  void on_routed_message(std::size_t route_index, std::shared_ptr<rclcpp::SerializedMessage> message);

  // 路由策略。
  void update_active_mode_from_controls();
  std::string resolve_mode_from_rules() const;
  rclcpp::QoS qos_for_route(const TopicRoute & route) const;
  bool is_known_mode(const std::string & mode) const;

  SwitcherConfig config_;
  std::string active_mode_;
  std::map<std::string, std::string> control_values_;
  std::vector<ControlInputRuntime> control_inputs_;
  std::vector<TopicRouteRuntime> topic_routes_;
};

}  // 命名空间 logical_channel_switcher

#endif  // LOGICAL_CHANNEL_SWITCHER__LOGICAL_CHANNEL_SWITCHER_HPP_
