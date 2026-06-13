#include "logical_channel_switcher/logical_channel_switcher.hpp"

#include <stdexcept>
#include <utility>

namespace logical_channel_switcher
{
LogicalChannelSwitcher::LogicalChannelSwitcher(const rclcpp::NodeOptions & options)
: rclcpp::Node("logical_channel_switcher", options)
{
  // Load route table.
  this->declare_parameter<std::string>("config_file", "");
  const auto config_file = this->get_parameter("config_file").as_string();
  if (config_file.empty()) {
    throw std::runtime_error("parameter 'config_file' is required");
  }

  config_ = load_config(config_file);
  active_mode_ = config_.initial_mode;

  // Create ROS sockets.
  create_control_subscription();
  create_topic_routes();

  // Show planned action routes. They are not forwarded yet.
  log_action_scaffold();

  RCLCPP_INFO(
    get_logger(),
    "logical channel switcher ready: control=%s initial_mode=%s",
    config_.control_topic.c_str(),
    active_mode_.c_str());
}

void LogicalChannelSwitcher::create_control_subscription()
{
  // Control socket: BT publishes the active delivery mode here.
  if (config_.control_type != "std_msgs/msg/String" || config_.control_field != "data") {
    throw std::runtime_error(
      "C++ scaffold currently supports std_msgs/msg/String data as the control socket");
  }

  control_subscription_ = this->create_subscription<std_msgs::msg::String>(
    config_.control_topic,
    rclcpp::QoS(config_.default_qos_depth),
    [this](const std_msgs::msg::String & message) {
      on_control_message(message);
    });
}

void LogicalChannelSwitcher::create_topic_routes()
{
  topic_routes_.reserve(config_.topics.size());

  for (const auto & route_config : config_.topics) {
    TopicRouteRuntime runtime;
    runtime.config = route_config;
    const auto qos = qos_for_route(route_config);

    // Output plugs: mode -> slave-side topic.
    for (const auto & output : route_config.outputs) {
      runtime.publishers.emplace(
        output.first,
        this->create_generic_publisher(output.second, route_config.msg_type, qos));
    }

    const auto route_index = topic_routes_.size();

    // Input socket: BT command topic for this route.
    runtime.subscription = this->create_generic_subscription(
      route_config.input_topic,
      route_config.msg_type,
      qos,
      [this, route_index](std::shared_ptr<rclcpp::SerializedMessage> message) {
        on_routed_message(route_index, std::move(message));
      });

    RCLCPP_INFO(
      get_logger(),
      "topic route '%s': input=%s type=%s modes=%zu",
      route_config.name.c_str(),
      route_config.input_topic.c_str(),
      route_config.msg_type.c_str(),
      route_config.outputs.size());

    topic_routes_.push_back(std::move(runtime));
  }
}

void LogicalChannelSwitcher::log_action_scaffold() const
{
  for (const auto & route : config_.actions) {
    RCLCPP_WARN(
      get_logger(),
      "action route scaffold only: name=%s source=%s action_type=%s targets=%zu",
      route.name.c_str(),
      route.source_action.c_str(),
      route.action_type.c_str(),
      route.targets.size());
  }
}

void LogicalChannelSwitcher::on_control_message(const std_msgs::msg::String & message)
{
  const auto & next_mode = message.data;

  // No work if the mode did not change.
  if (next_mode == active_mode_) {
    return;
  }

  // Unknown mode policy: fallback, reject, or accept.
  if (!is_known_mode(next_mode)) {
    if (!config_.fallback_mode.empty()) {
      RCLCPP_WARN(
        get_logger(),
        "unknown logical channel '%s'; falling back to '%s'",
        next_mode.c_str(),
        config_.fallback_mode.c_str());
      active_mode_ = config_.fallback_mode;
      return;
    }
    if (config_.reject_unknown_modes) {
      RCLCPP_WARN(
        get_logger(),
        "rejecting unknown logical channel '%s'; staying in '%s'",
        next_mode.c_str(),
        active_mode_.c_str());
      return;
    }
  }

  RCLCPP_INFO(
    get_logger(),
    "switching logical channel: %s -> %s",
    active_mode_.c_str(),
    next_mode.c_str());
  active_mode_ = next_mode;
}

void LogicalChannelSwitcher::on_routed_message(
  const std::size_t route_index,
  std::shared_ptr<rclcpp::SerializedMessage> message)
{
  auto & runtime = topic_routes_.at(route_index);
  const auto publisher = runtime.publishers.find(active_mode_);

  // Drop mail with no address for the active mode.
  if (publisher == runtime.publishers.end()) {
    if (!runtime.config.drop_unmatched_modes) {
      RCLCPP_DEBUG(
        get_logger(),
        "route '%s' has no output for active mode '%s'",
        runtime.config.name.c_str(),
        active_mode_.c_str());
    }
    return;
  }

  // Forward serialized bytes. No per-message conversion.
  publisher->second->publish(*message);
}

rclcpp::QoS LogicalChannelSwitcher::qos_for_route(const TopicRoute & route) const
{
  // Route value wins; otherwise use global default.
  const auto depth = route.qos_depth > 0 ? route.qos_depth : config_.default_qos_depth;
  return rclcpp::QoS(depth);
}

bool LogicalChannelSwitcher::is_known_mode(const std::string & mode) const
{
  if (mode == config_.initial_mode || mode == config_.fallback_mode) {
    return true;
  }

  // Legal modes are the keys in output maps.
  for (const auto & route : config_.topics) {
    if (route.outputs.find(mode) != route.outputs.end()) {
      return true;
    }
  }

  return false;
}

}  // namespace logical_channel_switcher
