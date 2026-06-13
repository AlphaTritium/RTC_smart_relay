# 使用 TODO 清单

本文按实际接线和调试顺序执行。每一步完成后再进入下一步。

## 0. 确认工作空间

进入工作空间根目录：

```bash
cd /home/rc3/Desktop/kfs_placement_comm
```

加载 ROS：

```bash
source /opt/ros/humble/setup.bash
```

确认包存在：

```bash
ls logical_channel_switcher auto_serial_bridge
```

## 1. 安装依赖

安装 switcher 依赖：

```bash
sudo apt update
sudo apt install ros-humble-rclcpp ros-humble-std-msgs ros-humble-geometry-msgs libyaml-cpp-dev
```

安装 bridge 常用工具：

```bash
sudo apt install python3-serial socat
```

确认 ROS 命令可用：

```bash
ros2 --help
```

## 2. 定义控制输入

编辑 switcher 路由表：

```bash
nano logical_channel_switcher/config/channel_routes.yaml
```

定义控制变量：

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
```

执行检查：

```bash
grep -n "control_inputs" logical_channel_switcher/config/channel_routes.yaml
```

当前限制：

```text
type 只能用 std_msgs/msg/String
field 只能用 data
条件只支持字符串相等
```

复杂判断请先在 BT / 决策节点中写代码，再发布简单字符串。

## 3. 定义规则

在同一个 YAML 中定义：

```yaml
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

规则含义：

```text
when 中所有变量都匹配 -> active_mode = mode
```

执行检查：

```bash
grep -n "mode_rules" logical_channel_switcher/config/channel_routes.yaml
```

## 4. 定义数据输入和输出

在 `topics` 下定义数据流：

```yaml
topics:
  - name: slave_motion_command
    msg_type: geometry_msgs/msg/Twist
    input_topic: /behavior_tree/slave_motion_cmd
    qos_depth: 10
    outputs:
      track: /cmd_vel
      restore: /slave_restore_cmd_vel
      stop: /slave_stop_cmd_vel
```

含义：

```text
BT 发布 /behavior_tree/slave_motion_cmd
active_mode=track   -> /cmd_vel
active_mode=restore -> /slave_restore_cmd_vel
active_mode=stop    -> /slave_stop_cmd_vel
```

执行检查：

```bash
grep -n "input_topic\\|outputs" logical_channel_switcher/config/channel_routes.yaml
```

## 5. 准备 auto_serial_bridge 协议文件

复制 sample：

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

确认协议文件存在：

```bash
test -f auto_serial_bridge/config/protocol.yaml && echo OK
```

## 6. 让 bridge 订阅 switcher 输出

规则：

```text
switcher outputs 中的 topic == bridge messages[*].sub_topic
```

例如 switcher：

```yaml
outputs:
  track: /cmd_vel
```

bridge 需要：

```yaml
messages:
  - name: "CmdVel"
    id: 0x01
    direction: "tx"
    sub_topic: "/cmd_vel"
    ros_msg: "geometry_msgs/msg/Twist"
```

执行检查：

```bash
grep -n "sub_topic" auto_serial_bridge/config/protocol.yaml
```

确认至少包含：

```text
/cmd_vel
/slave_restore_cmd_vel
/slave_place_trigger
/slave_stop_cmd_vel
```

## 7. 固定和授权 USB 串口

查看设备：

```bash
ls /dev/ttyACM* /dev/ttyUSB*
```

临时授权：

```bash
sudo chmod a+rw /dev/ttyACM0
```

推荐配置 udev：

```bash
cd auto_serial_bridge/scripts
sudo ./auto_udev.sh
cd ../..
```

插拔一次 USB 串口。

再次确认：

```bash
ls -l /dev/ttyACM0
```

如果 udev 脚本生成了固定别名，以实际别名修改：

```yaml
serial_controller:
  ros__parameters:
    port: "/dev/你的固定串口名"
```

## 8. 编译

修改 `auto_serial_bridge/config/protocol.yaml` 后必须重新编译 bridge：

```bash
source /opt/ros/humble/setup.bash
colcon build --packages-select auto_serial_bridge logical_channel_switcher --symlink-install
source install/setup.bash
```

只改 switcher 时：

```bash
colcon build --packages-select logical_channel_switcher --symlink-install
source install/setup.bash
```

## 9. 启动

终端 1：启动 bridge。

```bash
cd /home/rc3/Desktop/kfs_placement_comm
source install/setup.bash
ros2 launch auto_serial_bridge serial_bridge_by_node.launch.py
```

终端 2：启动 switcher。

```bash
cd /home/rc3/Desktop/kfs_placement_comm
source install/setup.bash
ros2 launch logical_channel_switcher channel_switcher.launch.py
```

## 10. 测试 switcher 路由

终端 3：监听 `/cmd_vel`。

```bash
source install/setup.bash
ros2 topic echo /cmd_vel
```

终端 4：发布控制变量。

```bash
source install/setup.bash
ros2 topic pub /placement/safety_state std_msgs/msg/String "{data: ok}" --once
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: track}" --once
```

终端 4：发布运动命令。

```bash
ros2 topic pub /behavior_tree/slave_motion_cmd geometry_msgs/msg/Twist \
"{linear: {x: 0.1, y: 0.0, z: 0.0}, angular: {x: 0.0, y: 0.0, z: 0.0}}" --once
```

通过标准：

```text
/cmd_vel 收到 Twist
```

## 11. 测试 stop 规则

终端 3：监听 stop 输出。

```bash
ros2 topic echo /slave_stop_cmd_vel
```

终端 4：

```bash
ros2 topic pub /placement/safety_state std_msgs/msg/String "{data: stop}" --once
ros2 topic pub /behavior_tree/slave_motion_cmd geometry_msgs/msg/Twist \
"{linear: {x: 0.0, y: 0.0, z: 0.0}, angular: {x: 0.0, y: 0.0, z: 0.0}}" --once
```

通过标准：

```text
/slave_stop_cmd_vel 收到 Twist
/cmd_vel 不应收到这条 Twist
```

## 12. 测试 bridge 是否接上

查看 topic 连接：

```bash
ros2 topic info /cmd_vel
```

期望：

```text
有 switcher publisher
有 auto_serial_bridge subscriber
```

查看类型：

```bash
ros2 topic type /cmd_vel
```

期望：

```text
geometry_msgs/msg/Twist
```

## 13. 运行自动测试

执行：

```bash
colcon test --packages-select logical_channel_switcher --event-handlers console_direct+
```

查看结果：

```bash
colcon test-result --verbose --test-result-base build/logical_channel_switcher/test_results
```

通过标准：

```text
0 failures
0 errors
```

## 14. 排错清单

没有输出：

```bash
ros2 topic echo /placement/channel_state
ros2 topic echo /placement/safety_state
ros2 topic echo /behavior_tree/slave_motion_cmd
ros2 topic echo /cmd_vel
```

bridge 没有订阅：

```bash
ros2 topic info /cmd_vel
grep -n "/cmd_vel" auto_serial_bridge/config/protocol.yaml
```

串口打不开：

```bash
ls /dev/ttyACM* /dev/ttyUSB*
ls -l /dev/ttyACM0
sudo chmod a+rw /dev/ttyACM0
```

YAML 写错：

```bash
colcon test --packages-select logical_channel_switcher --event-handlers console_direct+
```

## 15. 什么时候要手写条件代码

如果条件能写成字符串相等，用 `mode_rules`：

```yaml
when:
  task_state: place
  safety_state: ok
```

如果条件需要数值、时间、连续帧、滤波、传感器融合，在 BT / 决策节点中写代码：

```text
distance < 0.05
abs(error) < threshold
连续 N 帧满足条件
超时判断
```

然后发布简单状态：

```bash
ros2 topic pub /placement/target_state std_msgs/msg/String "{data: reached}" --once
```

再让 switcher 使用：

```yaml
when:
  target_state: reached
```
