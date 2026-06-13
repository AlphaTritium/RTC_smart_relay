#include "logical_channel_switcher/route_config.hpp"

#include <stdexcept>

#include "yaml-cpp/yaml.h"

namespace logical_channel_switcher
{
namespace
{

// 必填 YAML 字段。
const YAML::Node require_node(const YAML::Node & node, const std::string & key)
{
  const YAML::Node value = node[key];
  if (!value) {
    throw std::runtime_error("missing required field: " + key);
  }
  return value;
}

std::string require_string(const YAML::Node & node, const std::string & key)
{
  const YAML::Node value = require_node(node, key);
  // 必须是文本。
  if (!value.IsScalar()) {
    throw std::runtime_error("field must be a string: " + key);
  }
  const auto result = value.as<std::string>();
  if (result.empty()) {
    throw std::runtime_error("field must not be empty: " + key);
  }
  return result;
}

std::map<std::string, std::string> require_string_map(const YAML::Node & node, const std::string & key)
{
  const YAML::Node value = require_node(node, key);
  // 至少包含一个 模式 -> topic。
  if (!value.IsMap() || value.size() == 0) {
    throw std::runtime_error("field must be a non-empty map: " + key);
  }

  std::map<std::string, std::string> result;
  for (const auto & item : value) {
    result[item.first.as<std::string>()] = item.second.as<std::string>();
  }
  return result;
}

int optional_positive_int(const YAML::Node & node, const std::string & key, const int default_value)
{
  if (!node[key]) {
    return default_value;
  }

  const auto value = node[key].as<int>();
  if (value <= 0) {
    throw std::runtime_error("field must be a positive integer: " + key);
  }
  return value;
}

ControlInput parse_control_input(const YAML::Node & node)
{
  // 一个控制变量。当前只读取 std_msgs/msg/String.data。
  if (!node.IsMap()) {
    throw std::runtime_error("control input entries must be maps");
  }

  ControlInput input;
  input.name = require_string(node, "name");
  input.topic = require_string(node, "topic");
  input.type = node["type"] ? node["type"].as<std::string>() : "std_msgs/msg/String";
  input.field = node["field"] ? node["field"].as<std::string>() : "data";
  input.initial_value = node["initial_value"] ? node["initial_value"].as<std::string>() : "";
  return input;
}

ModeRule parse_mode_rule(const YAML::Node & node)
{
  // 所有 when 条件相等时，输出 mode。
  if (!node.IsMap()) {
    throw std::runtime_error("mode rule entries must be maps");
  }

  ModeRule rule;
  rule.name = require_string(node, "name");
  rule.mode = require_string(node, "mode");
  rule.when = require_string_map(node, "when");
  return rule;
}

TopicRoute parse_topic_route(const YAML::Node & node)
{
  // 一个输入口，加一组 模式 -> 输出口。
  if (!node.IsMap()) {
    throw std::runtime_error("topic route entries must be maps");
  }

  TopicRoute route;
  route.name = require_string(node, "name");
  route.msg_type = require_string(node, "msg_type");
  route.input_topic = require_string(node, "input_topic");
  route.outputs = require_string_map(node, "outputs");
  route.qos_depth = optional_positive_int(node, "qos_depth", 0);
  route.drop_unmatched_modes = node["drop_unmatched_modes"] ?
    node["drop_unmatched_modes"].as<bool>() : true;
  return route;
}

ActionRoute parse_action_route(const YAML::Node & node)
{
  // 仅解析元数据；当前不代理 action。
  if (!node.IsMap()) {
    throw std::runtime_error("action route entries must be maps");
  }

  ActionRoute route;
  route.name = require_string(node, "name");
  route.action_type = require_string(node, "action_type");
  route.source_action = require_string(node, "source_action");
  route.targets = require_string_map(node, "targets");
  return route;
}

}  // 匿名命名空间

SwitcherConfig load_config(const std::string & path)
{
  YAML::Node root = YAML::LoadFile(path);

  // 支持带命名空间或裸配置。
  if (root["logical_channel_switcher"]) {
    root = root["logical_channel_switcher"];
  }
  if (!root.IsMap()) {
    throw std::runtime_error("channel switcher config must be a map");
  }

  SwitcherConfig config;
  config.control_topic = root["control_topic"] ?
    root["control_topic"].as<std::string>() : "";
  config.control_type = root["control_type"] ?
    root["control_type"].as<std::string>() : "std_msgs/msg/String";
  config.control_field = root["control_field"] ?
    root["control_field"].as<std::string>() : "data";
  config.initial_mode = root["initial_mode"] ?
    root["initial_mode"].as<std::string>() : "idle";
  config.default_qos_depth = optional_positive_int(root, "default_qos_depth", 10);
  config.fallback_mode = root["fallback_mode"] ?
    root["fallback_mode"].as<std::string>() : "";
  config.reject_unknown_modes = root["reject_unknown_modes"] ?
    root["reject_unknown_modes"].as<bool>() : false;

  const YAML::Node control_inputs = root["control_inputs"];
  if (control_inputs) {
    if (!control_inputs.IsSequence()) {
      throw std::runtime_error("control_inputs must be a sequence");
    }
    for (const auto & input : control_inputs) {
      config.control_inputs.push_back(parse_control_input(input));
    }
  }

  if (config.control_inputs.empty()) {
    if (config.control_topic.empty()) {
      throw std::runtime_error("missing required field: control_topic");
    }
    ControlInput mode_input;
    mode_input.name = "mode";
    mode_input.topic = config.control_topic;
    mode_input.type = config.control_type;
    mode_input.field = config.control_field;
    mode_input.initial_value = config.initial_mode;
    config.control_inputs.push_back(mode_input);
  }

  const YAML::Node mode_rules = root["mode_rules"];
  if (mode_rules) {
    if (!mode_rules.IsSequence()) {
      throw std::runtime_error("mode_rules must be a sequence");
    }
    for (const auto & rule : mode_rules) {
      config.mode_rules.push_back(parse_mode_rule(rule));
    }
  }

  const YAML::Node topics = root["topics"];
  if (topics) {
    // topic 路由列表。
    if (!topics.IsSequence()) {
      throw std::runtime_error("topics must be a sequence");
    }
    for (const auto & topic : topics) {
      config.topics.push_back(parse_topic_route(topic));
    }
  }

  const YAML::Node actions = root["actions"];
  if (actions) {
    // action 占位列表。
    if (!actions.IsSequence()) {
      throw std::runtime_error("actions must be a sequence");
    }
    for (const auto & action : actions) {
      config.actions.push_back(parse_action_route(action));
    }
  }

  return config;
}

}  // 命名空间 logical_channel_switcher
