# Logical Channel Switcher

![ROS2](https://img.shields.io/badge/ROS2-Humble-blue)
![Ubuntu](https://img.shields.io/badge/Ubuntu-22.04-orange)
![License](https://img.shields.io/badge/License-Apache%202.0-green)

## 项目简介

一句话定义：

```text
根据一个或多个状态值，决定多个 ROS topic 的流向。
```

`logical_channel_switcher` 是一个 C++ ROS2 逻辑通道切换节点。

它像一个“智能继电器”：

- BT / 决策节点向输入 topic 发布命令。
- 控制 topic 发布当前模式，例如 `track`、`place`、`restore`。
- YAML 路由表定义每个模式下哪些输入接到哪些输出。
- 切换器根据当前模式转发消息。
- 当前模式没有对应输出时，消息会被丢弃。

本包不判断“是否到达目标点”，也不直接控制串口。它只根据另一个 ROS 数据通道给出的状态，切换 ROS topic 的信息流向。

典型链路：

```text
BT / 决策节点
  -> logical_channel_switcher 输入 topic
  -> logical_channel_switcher 当前模式对应输出 topic
  -> auto_serial_bridge sub_topic
  -> 串口
  -> STM 下位机
```

核心规则：

```text
logical_channel_switcher 的输出 topic == auto_serial_bridge 的 sub_topic
```

## 项目结构

```text
logical_channel_switcher/
├── config/
│   └── channel_routes.yaml          # 路由表：状态、输入 topic、输出 topic
├── include/logical_channel_switcher/
│   ├── logical_channel_switcher.hpp # 节点类定义
│   └── route_config.hpp             # YAML 配置结构体
├── launch/
│   └── channel_switcher.launch.py   # 启动文件
├── src/
│   ├── channel_switcher_main.cpp    # main 入口
│   ├── logical_channel_switcher.cpp # ROS 输入/输出口和转发逻辑
│   └── route_config.cpp             # YAML 解析和校验
└── test/
    └── test_route_config.cpp        # 配置解析测试
```

## 相关文档

- [FAQ.md](/home/rc3/Desktop/kfs_placement_comm/logical_channel_switcher/FAQ.md)：回答 topic/action、初始值、多变量条件、复杂条件硬编码、bridge 连接等问题。
- [TODO.md](/home/rc3/Desktop/kfs_placement_comm/logical_channel_switcher/TODO.md)：从依赖安装、输入/输出/规则定义、USB 固定、编译启动到测试的执行清单。

## 1. 安装依赖

在 Ubuntu 22.04 / ROS2 Humble 下执行：

```bash
sudo apt update
sudo apt install ros-humble-rclcpp ros-humble-std-msgs ros-humble-geometry-msgs libyaml-cpp-dev
```

确认 ROS 环境可用：

```bash
source /opt/ros/humble/setup.bash
ros2 --help
```

如果要完整连接下位机，还需要先准备 `auto_serial_bridge`。它已经在本工作空间中。

## 2. 配置逻辑通道

编辑：

```bash
nano logical_channel_switcher/config/channel_routes.yaml
```

默认配置包含四类输出模式：

```yaml
initial_mode: track
```

- `track`：连续发送运动命令。
- `place`：触发放置动作。
- `restore`：放置后恢复初始状态。
- `stop`：安全停止或阻断运动。

### 2.1 单变量控制

最简单用法是只用一个控制 topic：

```yaml
control_topic: /placement/channel_state
control_type: std_msgs/msg/String
control_field: data
```

BT 或状态机需要向该 topic 发布字符串：

```bash
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: track}" --once
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: place}" --once
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: restore}" --once
```

### 2.2 多变量控制

需要根据多个变量组合控制流向时，使用 `control_inputs` 和 `mode_rules`。

示例：

```yaml
control_inputs:
  - name: task_state
    topic: /placement/channel_state
    type: std_msgs/msg/String
    field: data
    initial_value: track
  - name: safety_state
    topic: /placement/safety_state
    type: std_msgs/msg/String
    field: data
    initial_value: ok

mode_rules:
  - name: safety_stop
    mode: stop
    when:
      safety_state: stop
  - name: track_when_safe
    mode: track
    when:
      task_state: track
      safety_state: ok
```

含义：

- 节点同时监听 `/placement/channel_state` 和 `/placement/safety_state`。
- 当 `safety_state == stop` 时，当前模式变成 `stop`。
- 当 `task_state == track` 且 `safety_state == ok` 时，当前模式变成 `track`。
- `when` 中所有条件都满足，规则才匹配。
- 规则按 YAML 顺序检查，先匹配的规则生效。

手动测试：

```bash
ros2 topic pub /placement/safety_state std_msgs/msg/String "{data: ok}" --once
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: track}" --once
```

触发停止：

```bash
ros2 topic pub /placement/safety_state std_msgs/msg/String "{data: stop}" --once
```

当前内置规则只支持字符串相等判断。如果需要判断数值大小、多个传感器阈值、超时、滤波、优先级抢占等复杂条件，需要在 BT / 决策节点里写代码，把判断结果转换成简单字符串状态，再发布给 switcher。

### 2.3 条件在代码哪里

如果你要给别人讲代码，按这个顺序讲：

1. 配置结构在：

   ```text
   include/logical_channel_switcher/route_config.hpp
   ```

   关键结构体：

   ```cpp
   struct ControlInput
   struct ModeRule
   struct TopicRoute
   struct SwitcherConfig
   ```

   对应关系：

   ```text
   ControlInput = 一个控制变量，例如 task_state / safety_state
   ModeRule     = 一条条件规则，例如 safety_state == stop
   TopicRoute   = 一条数据转发路线，例如 Twist 输入转到 /cmd_vel
   ```

2. YAML 解析在：

   ```text
   src/route_config.cpp
   ```

   关键函数：

   ```cpp
   parse_control_input()
   parse_mode_rule()
   parse_topic_route()
   load_config()
   ```

   其中：

   ```text
   parse_control_input() 读取 control_inputs
   parse_mode_rule()     读取 mode_rules
   parse_topic_route()   读取 topics
   load_config()         把整个 YAML 变成 SwitcherConfig
   ```

3. 控制变量监听在：

   ```text
   src/logical_channel_switcher.cpp
   ```

   关键函数：

   ```cpp
   create_control_subscriptions()
   on_control_message()
   ```

   其中：

   ```text
   create_control_subscriptions() 为每个 control_inputs 创建 ROS 订阅
   on_control_message() 收到控制变量后更新 control_values_
   ```

4. 条件判断在：

   ```cpp
   resolve_mode_from_rules()
   ```

   当前判断逻辑是：

   ```text
   遍历 mode_rules
   对每条 rule 检查 when 中所有变量
   全部相等 -> 返回该 rule.mode
   没有匹配 -> fallback_mode 或保持当前模式
   ```

   等价伪代码：

   ```cpp
   for rule in mode_rules:
     matched = true
     for condition in rule.when:
       if control_values[condition.name] != condition.expected:
         matched = false
     if matched:
       return rule.mode
   ```

5. 数据转发在：

   ```cpp
   on_routed_message()
   ```

   当前转发逻辑是：

   ```text
   收到 input_topic 消息
   查 active_mode_ 在 outputs 中有没有输出 topic
   有 -> 转发
   没有 -> 丢弃
   ```

### 2.4 什么时候需要手写条件代码

YAML 规则适合写这种条件：

```text
task_state == track
safety_state == ok
target_state == reached
```

也就是：

```yaml
when:
  task_state: track
  safety_state: ok
```

如果条件是下面这些，就需要用户在 BT / 决策节点里手写代码：

```text
distance < 0.05
abs(error_x) < threshold
连续 10 帧识别成功
3 秒内没有收到目标
多个传感器加权投票
根据模型输出动态选择任务
```

推荐做法：

1. 在 BT / 决策节点里写复杂判断。
2. 判断完成后发布简单字符串：

   ```bash
   ros2 topic pub /placement/target_state std_msgs/msg/String "{data: reached}" --once
   ```

3. switcher 只做组合路由：

   ```yaml
   mode_rules:
     - name: place_when_ready
       mode: place
       when:
         task_state: place
         target_state: reached
         safety_state: ok
   ```

如果必须把复杂判断硬编码进 switcher，可以改这里：

```text
src/logical_channel_switcher.cpp
```

优先改：

```cpp
resolve_mode_from_rules()
```

例如你想支持 `>`、`<`、`!=` 这种操作符，就需要：

1. 在 `route_config.hpp` 里扩展 `ModeRule` 的字段。
2. 在 `route_config.cpp` 里解析新字段。
3. 在 `resolve_mode_from_rules()` 里实现新比较逻辑。

但建议只在条件非常稳定、多个项目都会复用时才这样做。否则复杂条件放在 BT / 决策节点里更清楚。

运动命令路由：

```yaml
- name: slave_motion_command
  msg_type: geometry_msgs/msg/Twist
  input_topic: /behavior_tree/slave_motion_cmd
  outputs:
    track: /cmd_vel
    restore: /slave_restore_cmd_vel
    stop: /slave_stop_cmd_vel
```

含义：

- BT 向 `/behavior_tree/slave_motion_cmd` 发布 `Twist`。
- 当前模式是 `track` 时，转发到 `/cmd_vel`。
- 当前模式是 `restore` 时，转发到 `/slave_restore_cmd_vel`。
- 当前模式是 `stop` 时，转发到 `/slave_stop_cmd_vel`。
- 当前模式是 `place` 时，该路由没有输出，消息被丢弃。

放置触发路由：

```yaml
- name: placement_trigger
  msg_type: std_msgs/msg/Bool
  input_topic: /behavior_tree/place_trigger
  outputs:
    place: /slave_place_trigger
```

含义：

- BT 向 `/behavior_tree/place_trigger` 发布 `Bool`。
- 只有当前模式是 `place` 时，才转发到 `/slave_place_trigger`。

## 3. 连接 auto_serial_bridge

`logical_channel_switcher` 只负责 ROS topic 间转发。`auto_serial_bridge` 负责把 ROS topic 打包成串口协议帧。

先准备 bridge 协议文件：

```bash
cp auto_serial_bridge/config/protocol-sample.yaml auto_serial_bridge/config/protocol.yaml
```

编辑：

```bash
nano auto_serial_bridge/config/protocol.yaml
```

设置串口：

```yaml
serial_controller:
  ros__parameters:
    port: "/dev/ttyACM0"
    baudrate: 115200
```

如果你的设备不是 `/dev/ttyACM0`，先查看串口设备：

```bash
ls /dev/ttyACM* /dev/ttyUSB*
```

如果没有权限，临时加权限：

```bash
sudo chmod a+rw /dev/ttyACM0
```

更推荐使用 `auto_serial_bridge` 自带 udev 脚本：

```bash
cd auto_serial_bridge/scripts
sudo ./auto_udev.sh
cd ../..
```

然后插拔一次串口设备。

### 3.1 匹配 topic

必须保证：

```text
switcher 输出 topic == bridge sub_topic
```

例如 switcher 中：

```yaml
outputs:
  track: /cmd_vel
```

bridge 中需要：

```yaml
messages:
  - name: "CmdVel"
    id: 0x01
    direction: "tx"
    sub_topic: "/cmd_vel"
    ros_msg: "geometry_msgs/msg/Twist"
    fields:
      - { proto: "linear_x",  type: "f32", ros: "linear.x" }
      - { proto: "linear_y",  type: "f32", ros: "linear.y" }
      - { proto: "angular_z", type: "f32", ros: "angular.z" }
```

如果要把默认三个输出都接到下位机，bridge 的 `messages` 中需要类似配置：

```yaml
messages:
  - name: "CmdVel"
    id: 0x01
    direction: "tx"
    sub_topic: "/cmd_vel"
    ros_msg: "geometry_msgs/msg/Twist"
    fields:
      - { proto: "linear_x",  type: "f32", ros: "linear.x" }
      - { proto: "linear_y",  type: "f32", ros: "linear.y" }
      - { proto: "angular_z", type: "f32", ros: "angular.z" }

  - name: "RestoreCmdVel"
    id: 0x02
    direction: "tx"
    sub_topic: "/slave_restore_cmd_vel"
    ros_msg: "geometry_msgs/msg/Twist"
    fields:
      - { proto: "linear_x",  type: "f32", ros: "linear.x" }
      - { proto: "linear_y",  type: "f32", ros: "linear.y" }
      - { proto: "angular_z", type: "f32", ros: "angular.z" }

  - name: "PlaceTrigger"
    id: 0x03
    direction: "tx"
    sub_topic: "/slave_place_trigger"
    ros_msg: "std_msgs/msg/Bool"
    fields:
      - { proto: "place", type: "u8", ros: "data" }

  - name: "StopCmdVel"
    id: 0x04
    direction: "tx"
    sub_topic: "/slave_stop_cmd_vel"
    ros_msg: "geometry_msgs/msg/Twist"
    fields:
      - { proto: "linear_x",  type: "f32", ros: "linear.x" }
      - { proto: "linear_y",  type: "f32", ros: "linear.y" }
      - { proto: "angular_z", type: "f32", ros: "angular.z" }
```

注意：

- `id` 不能和其他消息冲突。
- `fields` 必须和下位机固件协议一致。
- 修改 `auto_serial_bridge/config/protocol.yaml` 后必须重新编译 bridge。

## 4. 编译

在工作空间根目录执行：

```bash
source /opt/ros/humble/setup.bash
colcon build --packages-select auto_serial_bridge logical_channel_switcher --symlink-install
source install/setup.bash
```

如果只改了 switcher：

```bash
colcon build --packages-select logical_channel_switcher --symlink-install
source install/setup.bash
```

如果改了 `auto_serial_bridge/config/protocol.yaml`：

```bash
colcon build --packages-select auto_serial_bridge --symlink-install
source install/setup.bash
```

## 5. 启动

终端 1：启动串口桥。

```bash
source install/setup.bash
ros2 launch auto_serial_bridge serial_bridge_by_node.launch.py
```

终端 2：启动逻辑通道切换器。

```bash
source install/setup.bash
ros2 launch logical_channel_switcher channel_switcher.launch.py
```

也可以只启动 switcher 做 topic 级测试：

```bash
source install/setup.bash
ros2 launch logical_channel_switcher channel_switcher.launch.py
```

## 6. 手动验证

终端 3：监听输出。

```bash
source install/setup.bash
ros2 topic echo /cmd_vel
```

终端 4：设置状态为 `track`。

```bash
source install/setup.bash
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: track}" --once
```

终端 4：发布运动命令。

```bash
ros2 topic pub /behavior_tree/slave_motion_cmd geometry_msgs/msg/Twist \
"{linear: {x: 0.1, y: 0.0, z: 0.0}, angular: {x: 0.0, y: 0.0, z: 0.0}}" --once
```

如果配置正确，终端 3 会看到 `/cmd_vel` 上出现该 `Twist`。

测试 `place`：

```bash
ros2 topic echo /slave_place_trigger
```

另一个终端执行：

```bash
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: place}" --once
ros2 topic pub /behavior_tree/place_trigger std_msgs/msg/Bool "{data: true}" --once
```

测试 `restore`：

```bash
ros2 topic echo /slave_restore_cmd_vel
```

另一个终端执行：

```bash
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: restore}" --once
ros2 topic pub /behavior_tree/slave_motion_cmd geometry_msgs/msg/Twist \
"{linear: {x: -0.1, y: 0.0, z: 0.0}, angular: {x: 0.0, y: 0.0, z: 0.0}}" --once
```

测试 `stop`：

```bash
ros2 topic echo /slave_stop_cmd_vel
```

另一个终端执行：

```bash
ros2 topic pub /placement/safety_state std_msgs/msg/String "{data: stop}" --once
ros2 topic pub /behavior_tree/slave_motion_cmd geometry_msgs/msg/Twist \
"{linear: {x: 0.0, y: 0.0, z: 0.0}, angular: {x: 0.0, y: 0.0, z: 0.0}}" --once
```

## 7. 确认 bridge 已接上

查看 `/cmd_vel` 的发布者和订阅者：

```bash
ros2 topic info /cmd_vel
```

期望看到：

- 1 个 publisher：`logical_channel_switcher`
- 1 个 subscriber：`auto_serial_bridge`

查看 topic 类型：

```bash
ros2 topic type /cmd_vel
```

期望：

```text
geometry_msgs/msg/Twist
```

如果 bridge 开了 debug，可以观察串口桥日志是否有打包和发送行为。

## 8. 自动测试

当前包内测试主要验证 YAML 解析和必填字段校验。

执行：

```bash
colcon test --packages-select logical_channel_switcher --event-handlers console_direct+
```

查看测试结果：

```bash
colcon test-result --verbose --test-result-base build/logical_channel_switcher/test_results
```

测试通过说明：

- `config/channel_routes.yaml` 能被正确读取。
- 路由字段符合预期。
- 缺少必填字段时会报错。

它不等于完整硬件闭环测试。完整测试还需要启动 switcher、bridge、假 BT 发布器和串口环回或真实 STM。

## 9. 常见修改

### 添加新的 BT 命令

编辑：

```bash
nano logical_channel_switcher/config/channel_routes.yaml
```

新增：

```yaml
- name: new_command
  msg_type: std_msgs/msg/UInt32
  input_topic: /behavior_tree/new_command
  outputs:
    track: /slave_new_command
```

如果该输出要发给下位机，还要在：

```bash
nano auto_serial_bridge/config/protocol.yaml
```

新增对应 `sub_topic: "/slave_new_command"` 的 `tx` 消息。

重新编译：

```bash
colcon build --packages-select auto_serial_bridge logical_channel_switcher --symlink-install
source install/setup.bash
```

### 添加新状态

在 switcher YAML 的某个 `outputs` 下新增状态名：

```yaml
outputs:
  track: /cmd_vel
  fine_adjust: /fine_adjust_cmd_vel
```

如果使用单变量控制，运行时发布同名状态：

```bash
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: fine_adjust}" --once
```

如果使用多变量控制，还要新增一条 `mode_rules`：

```yaml
mode_rules:
  - name: fine_adjust_when_safe
    mode: fine_adjust
    when:
      task_state: fine_adjust
      safety_state: ok
```

### 添加新的控制变量

新增一个控制输入：

```yaml
control_inputs:
  - name: target_state
    topic: /placement/target_state
    type: std_msgs/msg/String
    field: data
    initial_value: searching
```

在规则里使用它：

```yaml
mode_rules:
  - name: place_when_target_ready
    mode: place
    when:
      task_state: place
      target_state: reached
      safety_state: ok
```

发布测试：

```bash
ros2 topic pub /placement/target_state std_msgs/msg/String "{data: reached}" --once
```

### 需要自己写代码的条件

switcher 内置条件只做字符串相等：

```text
变量 == 期望字符串
```

下面这些条件不要写在 switcher 里，建议写在 BT / 决策节点里：

- `x > 0.5`
- `abs(error) < threshold`
- 连续 N 帧满足条件
- 超时判断
- 多传感器融合
- 根据算法输出动态选择状态

做法：

1. 在 BT / 决策节点里写复杂判断。
2. 输出简单状态字符串，例如 `target_reached`、`unsafe`、`fine_adjust`。
3. switcher 只根据这些字符串做路由。

### 调整队列深度

全局默认：

```yaml
default_qos_depth: 10
```

单路由覆盖：

```yaml
qos_depth: 3
```

高频运动命令可以用较大队列，触发类命令可以用较小队列。

### 收紧未知状态处理

开发阶段建议：

```yaml
reject_unknown_modes: false
fallback_mode: track
```

稳定后可改为：

```yaml
reject_unknown_modes: true
fallback_mode: track
```

## 10. 排错

### switcher 启动失败

检查 launch 是否能找到配置文件：

```bash
ros2 launch logical_channel_switcher channel_switcher.launch.py
```

检查 YAML 必填字段：

```bash
python3 - <<'PY'
import yaml
with open('logical_channel_switcher/config/channel_routes.yaml', 'r', encoding='utf-8') as f:
    print(yaml.safe_load(f).keys())
PY
```

必填字段包括：

- `control_topic`
- `topics[*].name`
- `topics[*].msg_type`
- `topics[*].input_topic`
- `topics[*].outputs`

### 输入有消息，输出没有消息

检查当前状态：

```bash
ros2 topic echo /placement/channel_state
```

检查输入 topic：

```bash
ros2 topic echo /behavior_tree/slave_motion_cmd
```

检查输出 topic：

```bash
ros2 topic echo /cmd_vel
```

检查当前状态是否存在于该路由的 `outputs` 中。

### bridge 没有订阅输出 topic

检查：

```bash
ros2 topic info /cmd_vel
```

如果没有 bridge subscriber，检查：

```bash
grep -n "sub_topic" auto_serial_bridge/config/protocol.yaml
```

确认存在：

```yaml
sub_topic: "/cmd_vel"
```

然后重新编译并 source：

```bash
colcon build --packages-select auto_serial_bridge --symlink-install
source install/setup.bash
```

### 串口打不开

查看设备：

```bash
ls /dev/ttyACM* /dev/ttyUSB*
```

查看权限：

```bash
ls -l /dev/ttyACM0
```

临时授权：

```bash
sudo chmod a+rw /dev/ttyACM0
```

或配置 udev：

```bash
cd auto_serial_bridge/scripts
sudo ./auto_udev.sh
cd ../..
```

## 11. 建议的端到端小项目

建议新增一个 `placement_loop_demo` 包，用来在真实 BT 和真实 STM 未完成前测试整条链路。

功能：

1. 假 BT 节点按顺序发布状态：`track -> place -> restore`。
2. 假 BT 节点发布 `/behavior_tree/slave_motion_cmd`。
3. 假 BT 节点发布 `/behavior_tree/place_trigger`。
4. 观察节点订阅 `/cmd_vel`、`/slave_place_trigger`、`/slave_restore_cmd_vel`、`/slave_stop_cmd_vel`。
5. 测试每条消息只在正确状态下出现。

通过标准：

```text
track   : /behavior_tree/slave_motion_cmd -> /cmd_vel
place   : /behavior_tree/place_trigger    -> /slave_place_trigger
restore : /behavior_tree/slave_motion_cmd -> /slave_restore_cmd_vel
stop    : /behavior_tree/slave_motion_cmd -> /slave_stop_cmd_vel
```

该小项目可以进一步接入 `auto_serial_bridge` 的 socat 串口环回测试，验证 ROS topic 到串口帧的完整链路。
