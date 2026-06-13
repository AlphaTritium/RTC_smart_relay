# 常见问题 FAQ

## 1. 这个包一句话是做什么的？

根据一个或多个状态值，决定多个 ROS topic 的流向。

它像一个智能继电器：

```text
控制变量 A/B/C
  -> 规则判断
  -> 得到 active_mode
  -> 控制数据流 X/Y/Z 转发到不同输出 topic
```

它不负责路径规划、不判断是否到位、不直接操作串口。它只切换 ROS topic 的数据流向。

## 2. `control_inputs.topic` 是 action server 吗？

不是。

当前 `control_inputs.topic` 是普通 ROS topic 订阅。

例如：

```yaml
control_inputs:
  - name: task_state
    topic: /placement/channel_state
    type: std_msgs/msg/String
    field: data
```

程序会订阅：

```text
/placement/channel_state
```

消息类型当前固定为：

```text
std_msgs/msg/String
```

当前程序不连接 action server。`actions:` 只是未来扩展占位。

## 3. `initial_value` 是什么？

`initial_value` 是用户定义的默认值。

它不是 topic 的输出，也不是自动读取出来的值。

例如：

```yaml
- name: safety_state
  topic: /placement/safety_state
  initial_value: ok
```

表示在 `/placement/safety_state` 第一条消息到达前，程序先认为：

```text
safety_state == ok
```

收到第一条消息后，这个值会被真实 topic 消息覆盖。

## 4. 当前条件是不是只能接受字符串？

是。

当前控制输入固定支持：

```yaml
type: std_msgs/msg/String
field: data
```

当前规则只支持字符串相等：

```yaml
when:
  task_state: track
  safety_state: ok
```

等价于：

```text
task_state == "track" && safety_state == "ok"
```

## 5. 是否支持多变量条件？

支持。

使用：

```yaml
control_inputs:
  - name: task_state
    topic: /placement/channel_state
    initial_value: track
  - name: safety_state
    topic: /placement/safety_state
    initial_value: ok

mode_rules:
  - name: track_when_safe
    mode: track
    when:
      task_state: track
      safety_state: ok
```

程序会同时监听多个控制 topic，保存每个变量的最新值，然后按 `mode_rules` 判断当前模式。

规则按 YAML 顺序检查。先匹配的规则生效。

## 6. 多变量条件在代码哪里执行？

配置结构在：

```text
include/logical_channel_switcher/route_config.hpp
```

关键结构：

```cpp
struct ControlInput
struct ModeRule
```

YAML 解析在：

```text
src/route_config.cpp
```

关键函数：

```cpp
parse_control_input()
parse_mode_rule()
load_config()
```

控制 topic 订阅在：

```text
src/logical_channel_switcher.cpp
```

关键函数：

```cpp
create_control_subscriptions()
on_control_message()
```

规则判断在：

```cpp
resolve_mode_from_rules()
```

当前逻辑：

```text
遍历 mode_rules
  遍历 rule.when
    检查 control_values[变量名] 是否等于期望值
  全部相等则返回 rule.mode
没有规则匹配则使用 fallback_mode 或保持当前模式
```

## 7. 数据 topic 在哪里转发？

数据输入和输出在 YAML 的 `topics` 下定义：

```yaml
topics:
  - name: slave_motion_command
    msg_type: geometry_msgs/msg/Twist
    input_topic: /behavior_tree/slave_motion_cmd
    outputs:
      track: /cmd_vel
      restore: /slave_restore_cmd_vel
      stop: /slave_stop_cmd_vel
```

转发代码在：

```cpp
on_routed_message()
```

逻辑：

```text
收到 input_topic 消息
读取 active_mode
查 outputs[active_mode]
有输出则转发
无输出则丢弃
```

## 8. 它怎么和 auto_serial_bridge 连接？

核心规则：

```text
logical_channel_switcher 输出 topic == auto_serial_bridge sub_topic
```

例如 switcher 输出：

```yaml
outputs:
  track: /cmd_vel
```

bridge 中必须有：

```yaml
messages:
  - name: "CmdVel"
    direction: "tx"
    sub_topic: "/cmd_vel"
    ros_msg: "geometry_msgs/msg/Twist"
```

链路是：

```text
BT / 决策节点
  -> switcher input_topic
  -> switcher outputs[active_mode]
  -> auto_serial_bridge sub_topic
  -> USB 串口
  -> STM 下位机
```

## 9. `auto_udev.sh` 和 switcher 有什么关系？

`auto_udev.sh` 不影响 switcher 的路由逻辑。

它只解决 USB 串口设备名和权限问题，让 `auto_serial_bridge` 更稳定地打开串口。

执行：

```bash
cd auto_serial_bridge/scripts
sudo ./auto_udev.sh
cd ../..
```

然后插拔一次 USB 串口设备。

## 10. 如何支持复杂条件？

当前内置条件只支持字符串相等。

复杂条件建议放在 BT / 决策节点中写代码。

例如这些条件不要直接写进 switcher：

```text
distance < 0.05
abs(error_x) < threshold
连续 10 帧识别成功
3 秒未收到目标
多个传感器投票
```

推荐做法：

1. 在 BT / 决策节点里订阅传感器和算法输出。
2. 在 BT / 决策节点里写复杂判断。
3. 判断结果发布成简单字符串。

例如：

```bash
ros2 topic pub /placement/target_state std_msgs/msg/String "{data: reached}" --once
```

然后 switcher 只写：

```yaml
mode_rules:
  - name: place_when_ready
    mode: place
    when:
      task_state: place
      target_state: reached
      safety_state: ok
```

## 11. 如果必须把复杂条件硬编码进 switcher，改哪里？

优先改：

```text
src/logical_channel_switcher.cpp
```

核心函数：

```cpp
resolve_mode_from_rules()
```

如果只想临时写死逻辑，可以在这里手写：

```cpp
if (
  control_values_.at("task_state") == "place" &&
  control_values_.at("target_state") == "reached" &&
  control_values_.at("safety_state") == "ok")
{
  return "place";
}
```

如果要让 YAML 支持操作符，例如：

```yaml
when:
  distance:
    op: less_than
    value: 0.05
```

需要改三处：

1. `include/logical_channel_switcher/route_config.hpp`
   扩展 `ModeRule` 的数据结构。
2. `src/route_config.cpp`
   解析新的 YAML 条件格式。
3. `src/logical_channel_switcher.cpp`
   在 `resolve_mode_from_rules()` 中实现 `less_than`、`greater_than`、`not_equal` 等比较。

只有当复杂条件稳定、可复用、多个项目都需要时，才建议这样改。否则上游 BT / 决策节点更适合写复杂逻辑。

## 12. 当前支持 action 吗？

不支持运行时 action 转发。

YAML 中的：

```yaml
actions:
  - name: placement_sequence
```

只是占位，用来记录未来可能的 action 接口。

如果要真正支持 action，需要新增 action client/server 转发逻辑。这和 topic 转发不是同一种机制。

## 13. 怎么判断程序是否工作？

先启动 switcher：

```bash
source install/setup.bash
ros2 launch logical_channel_switcher channel_switcher.launch.py
```

查看输出：

```bash
ros2 topic echo /cmd_vel
```

发布控制变量：

```bash
ros2 topic pub /placement/safety_state std_msgs/msg/String "{data: ok}" --once
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: track}" --once
```

发布数据：

```bash
ros2 topic pub /behavior_tree/slave_motion_cmd geometry_msgs/msg/Twist \
"{linear: {x: 0.1, y: 0.0, z: 0.0}, angular: {x: 0.0, y: 0.0, z: 0.0}}" --once
```

如果 `/cmd_vel` 收到消息，说明 switcher 路由工作。

## 14. 怎么判断 bridge 是否接上？

启动 bridge 后执行：

```bash
ros2 topic info /cmd_vel
```

期望看到：

```text
Publisher: logical_channel_switcher
Subscriber: auto_serial_bridge
```

如果没有 subscriber，检查 `auto_serial_bridge/config/protocol.yaml` 中是否有：

```yaml
sub_topic: "/cmd_vel"
```

修改后重新编译：

```bash
colcon build --packages-select auto_serial_bridge --symlink-install
source install/setup.bash
```
