#include "logical_channel_switcher/route_config.hpp"

#include <stdexcept>

#include "yaml-cpp/yaml.h"

namespace logical_channel_switcher
{
namespace
{

// Required YAML key.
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
  // Must be scalar text.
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
  // Must contain at least one mode -> topic entry.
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

TopicRoute parse_topic_route(const YAML::Node & node)
{
  // One input socket plus mode -> output topics.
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
  // Metadata only. Action proxying is not implemented.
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

}  // namespace

SwitcherConfig load_config(const std::string & path)
{
  YAML::Node root = YAML::LoadFile(path);

  // Accept namespaced or raw config.
  if (root["logical_channel_switcher"]) {
    root = root["logical_channel_switcher"];
  }
  if (!root.IsMap()) {
    throw std::runtime_error("channel switcher config must be a map");
  }

  SwitcherConfig config;
  config.control_topic = require_string(root, "control_topic");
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

  const YAML::Node topics = root["topics"];
  if (topics) {
    // Topic route list.
    if (!topics.IsSequence()) {
      throw std::runtime_error("topics must be a sequence");
    }
    for (const auto & topic : topics) {
      config.topics.push_back(parse_topic_route(topic));
    }
  }

  const YAML::Node actions = root["actions"];
  if (actions) {
    // Planned action route list.
    if (!actions.IsSequence()) {
      throw std::runtime_error("actions must be a sequence");
    }
    for (const auto & action : actions) {
      config.actions.push_back(parse_action_route(action));
    }
  }

  return config;
}

}  // namespace logical_channel_switcher
