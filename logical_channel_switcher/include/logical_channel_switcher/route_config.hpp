#ifndef LOGICAL_CHANNEL_SWITCHER__ROUTE_CONFIG_HPP_
#define LOGICAL_CHANNEL_SWITCHER__ROUTE_CONFIG_HPP_

#include <map>
#include <string>
#include <vector>

namespace logical_channel_switcher
{

struct ControlInput
{
  // 控制变量名，用于 mode_rules.when。
  std::string name;
  // 控制变量 topic；当前固定为 std_msgs/msg/String.data。
  std::string topic;
  std::string type;
  std::string field;
  // 未收到第一条消息前的变量值。
  std::string initial_value;
};

struct ModeRule
{
  // 规则名：用于日志和测试。
  std::string name;
  // 所有条件都匹配时切换到该模式。
  std::string mode;
  // 变量名 -> 期望值。当前只支持字符串相等。
  std::map<std::string, std::string> when;
};

struct TopicRoute
{
  // 路由名：用于日志和测试。
  std::string name;
  // ROS 消息类型，例如 "geometry_msgs/msg/Twist"。
  std::string msg_type;
  // BT、规划器或测试节点发布命令的输入 topic。
  std::string input_topic;
  // 模式名到下位机侧输出 topic 的映射。
  std::map<std::string, std::string> outputs;
  // 单路由队列深度；0 表示使用全局默认值。
  int qos_depth{0};
  // true 静默丢弃无匹配模式消息；false 打 debug 日志。
  bool drop_unmatched_modes{true};
};

struct ActionRoute
{
  // action 转发预留元数据。
  std::string name;
  std::string action_type;
  std::string source_action;
  std::map<std::string, std::string> targets;
};

struct SwitcherConfig
{
  // 旧版单控制输入口；保留用于兼容老配置。
  std::string control_topic;
  std::string control_type;
  std::string control_field;
  // 第一条控制消息到达前的默认模式。
  std::string initial_mode;
  // 默认队列深度；可被单路由覆盖。
  int default_qos_depth{10};
  // 未知模式回退目标；为空时不回退。
  std::string fallback_mode;
  // true 表示拒绝未知模式。
  bool reject_unknown_modes{false};
  // 多控制变量输入。为空时由旧版 control_topic 自动生成一个 mode 变量。
  std::vector<ControlInput> control_inputs;
  // 多变量模式规则。为空时直接用 mode 变量作为 active_mode。
  std::vector<ModeRule> mode_rules;
  std::vector<TopicRoute> topics;
  std::vector<ActionRoute> actions;
};

// 加载并校验 YAML 路由文件。
SwitcherConfig load_config(const std::string & path);

}  // 命名空间 logical_channel_switcher

#endif  // LOGICAL_CHANNEL_SWITCHER__ROUTE_CONFIG_HPP_
