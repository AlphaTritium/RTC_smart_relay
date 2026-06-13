#include "logical_channel_switcher/logical_channel_switcher.hpp"

#include <stdexcept>
#include <utility>

namespace logical_channel_switcher
{
LogicalChannelSwitcher::LogicalChannelSwitcher(const rclcpp::NodeOptions & options)
: rclcpp::Node("logical_channel_switcher", options)
{
  // 加载路由表。
  this->declare_parameter<std::string>("config_file", "");
  const auto config_file = this->get_parameter("config_file").as_string();
  if (config_file.empty()) {
    throw std::runtime_error("parameter 'config_file' is required");
  }

  config_ = load_config(config_file);
  active_mode_ = config_.initial_mode;

  // 创建 ROS 输入口和输出口。
  create_control_subscriptions();
  create_topic_routes();

  // 打印 action 占位配置；当前不转发 action。
  log_action_scaffold();

  RCLCPP_INFO(
    get_logger(),
    "logical channel switcher ready: control=%s initial_mode=%s",
    config_.control_topic.c_str(),
    active_mode_.c_str());
}

void LogicalChannelSwitcher::create_control_subscriptions()
{
  control_inputs_.reserve(config_.control_inputs.size());

  for (const auto & input_config : config_.control_inputs) {
    // 控制输入口：BT 在这里发布状态变量。
    if (input_config.type != "std_msgs/msg/String" || input_config.field != "data") {
      throw std::runtime_error(
        "C++ scaffold currently supports std_msgs/msg/String data as control inputs");
    }

    control_values_[input_config.name] = input_config.initial_value;

    ControlInputRuntime runtime;
    runtime.config = input_config;
    runtime.subscription = this->create_subscription<std_msgs::msg::String>(
      input_config.topic,
      rclcpp::QoS(config_.default_qos_depth),
      [this, input_name = input_config.name](const std_msgs::msg::String & message) {
        on_control_message(input_name, message);
      });

    RCLCPP_INFO(
      get_logger(),
      "control input '%s': topic=%s initial=%s",
      input_config.name.c_str(),
      input_config.topic.c_str(),
      input_config.initial_value.c_str());

    control_inputs_.push_back(std::move(runtime));
  }

  update_active_mode_from_controls();
}

void LogicalChannelSwitcher::create_topic_routes()
{
  topic_routes_.reserve(config_.topics.size());

  for (const auto & route_config : config_.topics) {
    TopicRouteRuntime runtime;
    runtime.config = route_config;
    const auto qos = qos_for_route(route_config);

    // 输出口：模式 -> 下位机侧 topic。
    for (const auto & output : route_config.outputs) {
      runtime.publishers.emplace(
        output.first,
        this->create_generic_publisher(output.second, route_config.msg_type, qos));
    }

    const auto route_index = topic_routes_.size();

    // 输入口：该路由对应的 BT 命令 topic。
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

void LogicalChannelSwitcher::on_control_message(
  const std::string & input_name,
  const std_msgs::msg::String & message)
{
  control_values_[input_name] = message.data;
  update_active_mode_from_controls();
}

void LogicalChannelSwitcher::update_active_mode_from_controls()
{
  const auto next_mode = resolve_mode_from_rules();
  // 模式不变时不处理。
  if (next_mode == active_mode_) {
    return;
  }

  // 未知模式策略：回退、拒绝或接受。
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

std::string LogicalChannelSwitcher::resolve_mode_from_rules() const
{
  if (config_.mode_rules.empty()) {
    const auto mode = control_values_.find("mode");
    return mode == control_values_.end() ? config_.initial_mode : mode->second;
  }

  for (const auto & rule : config_.mode_rules) {
    bool matched = true;
    for (const auto & condition : rule.when) {
      const auto current = control_values_.find(condition.first);
      if (current == control_values_.end() || current->second != condition.second) {
        matched = false;
        break;
      }
    }
    if (matched) {
      return rule.mode;
    }
  }

  return config_.fallback_mode.empty() ? active_mode_ : config_.fallback_mode;
}

void LogicalChannelSwitcher::on_routed_message(
  const std::size_t route_index,
  std::shared_ptr<rclcpp::SerializedMessage> message)
{
  auto & runtime = topic_routes_.at(route_index);
  const auto publisher = runtime.publishers.find(active_mode_);

  // 当前模式没有输出口时丢弃。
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

  // 直接转发序列化数据，不做消息转换。
  publisher->second->publish(*message);
}

rclcpp::QoS LogicalChannelSwitcher::qos_for_route(const TopicRoute & route) const
{
  // 路由配置优先，否则使用全局默认值。
  const auto depth = route.qos_depth > 0 ? route.qos_depth : config_.default_qos_depth;
  return rclcpp::QoS(depth);
}

bool LogicalChannelSwitcher::is_known_mode(const std::string & mode) const
{
  if (mode == config_.initial_mode || mode == config_.fallback_mode) {
    return true;
  }

  // 合法模式来自 outputs 的键。
  for (const auto & route : config_.topics) {
    if (route.outputs.find(mode) != route.outputs.end()) {
      return true;
    }
  }

  return false;
}

}  // 命名空间 logical_channel_switcher
