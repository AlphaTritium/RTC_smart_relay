# Logical Channel Switcher

`logical_channel_switcher` is a C++ ROS 2 routing node.

Think of it as a smart relay:

- Data arrives on input topics.
- The control topic carries the relay state: `track`, `place`, or `restore`.
- The YAML file defines which relay contacts are connected in each state.
- The switcher reads the current state and forwards each message to the matching output topic.
- If that input has no output in the current state, the message is blocked.

This package does not decide when the robot has reached the placement target. It only routes commands after another node, such as a behavior tree or state machine, makes that decision.

## Requirements

- ROS 2 Humble or compatible ROS 2 distro.
- `rclcpp`
- `std_msgs`
- `geometry_msgs` for the sample config.
- `yaml-cpp`
- `auto_serial_bridge` when testing real or loopback serial output.

Install common dependencies:

```bash
sudo apt install ros-humble-rclcpp ros-humble-std-msgs ros-humble-geometry-msgs libyaml-cpp-dev
```

## Run

From the workspace root:

```bash
colcon build --packages-select logical_channel_switcher --symlink-install
source install/setup.bash
ros2 launch logical_channel_switcher channel_switcher.launch.py
```

Drive the state by hand:

```bash
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: track}" --once
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: place}" --once
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: restore}" --once
```

## Where To Change Things

Add a new BT command:

1. Add a new item under `topics`.
2. Set `msg_type` to the ROS type.
3. Set `input_topic` to the BT output.
4. Add output topics under the modes that should deliver it.

Add a new state:

1. Add the state name as a key under one or more `outputs`.
2. Publish that same string on `control_topic`.

Connect to the slave device:

1. Choose the output topic in `outputs`.
2. Make `auto_serial_bridge/config/protocol.yaml` use that topic as a `sub_topic` for a `tx` or `both` message.
3. Rebuild `auto_serial_bridge` if its protocol YAML changed.

Change queue behavior:

1. Use `default_qos_depth` for all routes.
2. Use `topics[*].qos_depth` when one route needs a different queue.

Make state handling stricter:

1. Set `reject_unknown_modes: true`.
2. Keep `fallback_mode` empty if unknown states should be ignored.
3. Set `fallback_mode` if unknown states should return to a safe mode.

## How It Works

At startup:

1. `channel_switcher.launch.py` starts the C++ executable.
2. The launch file passes `config/channel_routes.yaml` as `config_file`.
3. `route_config.cpp` parses the YAML into `SwitcherConfig`.
4. `LogicalChannelSwitcher` stores `initial_mode` as the active mode.
5. It creates one state subscription on `control_topic`.
6. It creates one input subscription per `topics[*].input_topic`.
7. It creates one output publisher per `topics[*].outputs` entry.

At runtime:

1. The BT publishes a state string to `/placement/channel_state`.
2. `on_control_message()` updates `active_mode_`.
3. The BT publishes a command message to an input topic.
4. `on_routed_message()` looks up the current mode in that route's `outputs`.
5. If it finds a matching output, it publishes the same serialized message bytes to that topic.
6. If it does not find a matching output, it drops the message.

Example with the default config:

- Active mode is `track`.
- BT publishes `geometry_msgs/msg/Twist` to `/behavior_tree/slave_motion_cmd`.
- The route `slave_motion_command` has `track: /cmd_vel`.
- The switcher forwards the Twist to `/cmd_vel`.
- `auto_serial_bridge` should subscribe to `/cmd_vel` if its protocol YAML maps that topic to the STM board.

Placement example:

- BT changes state to `place`.
- BT publishes `std_msgs/msg/Bool` to `/behavior_tree/place_trigger`.
- The route `placement_trigger` has `place: /slave_place_trigger`.
- The switcher forwards the Bool to `/slave_place_trigger`.

Restore example:

- BT changes state to `restore`.
- BT publishes `geometry_msgs/msg/Twist` to `/behavior_tree/slave_motion_cmd`.
- The same input route now sends the Twist to `/slave_restore_cmd_vel`.

## Complete The Connection With auto_serial_bridge

The switcher only moves ROS messages between ROS topics. `auto_serial_bridge`
takes a ROS topic and turns it into serial packets for the slave STM board.

The connection is:

```text
BT / decision node
  -> logical_channel_switcher input_topic
  -> logical_channel_switcher outputs[active_mode]
  -> auto_serial_bridge sub_topic
  -> serial port
  -> STM slave board
```

The important rule:

```text
logical_channel_switcher output topic == auto_serial_bridge sub_topic
```

Default example:

```yaml
# logical_channel_switcher/config/channel_routes.yaml
outputs:
  track: /cmd_vel
```

```yaml
# auto_serial_bridge/config/protocol.yaml
messages:
  - name: "CmdVel"
    direction: "tx"
    sub_topic: "/cmd_vel"
    ros_msg: "geometry_msgs/msg/Twist"
```

Here the switcher forwards a `Twist` to `/cmd_vel`, and
`auto_serial_bridge` listens to `/cmd_vel` and packs it into a serial frame.

### Bridge Setup

`auto_serial_bridge` requires a real local protocol file:

```bash
cp auto_serial_bridge/config/protocol-sample.yaml auto_serial_bridge/config/protocol.yaml
```

Edit:

```text
auto_serial_bridge/config/protocol.yaml
```

Set the serial port:

```yaml
serial_controller:
  ros__parameters:
    port: "/dev/ttyACM0"
    baudrate: 115200
```

Set or add `messages` entries whose `sub_topic` values match the switcher
outputs.

For the default switcher routes, the bridge needs TX messages like these:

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
```

Use IDs that do not conflict with other bridge messages. The exact packet fields
must match what the STM firmware expects.

### Build Both Packages

When `auto_serial_bridge/config/protocol.yaml` changes, rebuild the bridge. Its
protocol code is generated at build time.

```bash
colcon build --packages-select auto_serial_bridge logical_channel_switcher --symlink-install
source install/setup.bash
```

### Run Both Nodes

Terminal 1:

```bash
source install/setup.bash
ros2 launch auto_serial_bridge serial_bridge_by_node.launch.py
```

Terminal 2:

```bash
source install/setup.bash
ros2 launch logical_channel_switcher channel_switcher.launch.py
```

Terminal 3, manual smoke test:

```bash
ros2 topic pub /placement/channel_state std_msgs/msg/String "{data: track}" --once
ros2 topic pub /behavior_tree/slave_motion_cmd geometry_msgs/msg/Twist \
"{linear: {x: 0.1, y: 0.0, z: 0.0}, angular: {x: 0.0, y: 0.0, z: 0.0}}" --once
```

Expected path:

```text
/behavior_tree/slave_motion_cmd -> /cmd_vel -> auto_serial_bridge -> serial
```

### Debug The Connection

Check that the switcher output exists:

```bash
ros2 topic echo /cmd_vel
```

Check that the bridge subscribes to it:

```bash
ros2 topic info /cmd_vel
```

You should see one publisher from the switcher and one subscriber from
`auto_serial_bridge`.

If the bridge does not start:

- Confirm `auto_serial_bridge/config/protocol.yaml` exists before building.
- Confirm the serial port path is correct.
- Confirm the user has permission to access the serial device.
- Confirm the STM firmware uses the generated protocol from
  `auto_serial_bridge/mcu_output`.

## Main Files

- [config/channel_routes.yaml](/home/rc3/Desktop/kfs_placement_comm/logical_channel_switcher/config/channel_routes.yaml): edit routes, topics, states, QoS.
- [src/route_config.cpp](/home/rc3/Desktop/kfs_placement_comm/logical_channel_switcher/src/route_config.cpp): YAML parsing and validation.
- [src/logical_channel_switcher.cpp](/home/rc3/Desktop/kfs_placement_comm/logical_channel_switcher/src/logical_channel_switcher.cpp): ROS subscriptions, publishers, and routing.
- [launch/channel_switcher.launch.py](/home/rc3/Desktop/kfs_placement_comm/logical_channel_switcher/launch/channel_switcher.launch.py): launch entry point.

## YAML Fields

Top-level fields:

- `control_topic`: state topic. Default sample: `/placement/channel_state`.
- `control_type`: currently must be `std_msgs/msg/String`.
- `control_field`: currently must be `data`.
- `initial_mode`: mode used before the first state message.
- `default_qos_depth`: queue depth for control and routes without an override.
- `reject_unknown_modes`: reject state strings that are not in any output map.
- `fallback_mode`: mode to use when an unknown state arrives.

Route fields:

- `name`: route name for logs.
- `msg_type`: ROS message type to forward.
- `input_topic`: BT or decision-node topic.
- `qos_depth`: optional queue depth for this route.
- `outputs`: map of `mode: output_topic`.
- `drop_unmatched_modes`: optional. If false, logs debug messages when a route receives data in a mode with no output.

Action fields:

- `actions` are placeholders only.
- The node logs them but does not proxy ROS actions yet.

## Why Generic Routing

The switcher uses `rclcpp` generic publishers and subscriptions for command routes.

That means it forwards serialized ROS message bytes. It does not need C++ code for every message type. A `Twist`, `Bool`, or future custom message can use the same routing code as long as:

- `msg_type` is correct.
- The input publisher and output subscriber use the same ROS message type.
- The needed message package exists at runtime.

The control topic is different. It is typed as `std_msgs/msg/String` because state switching should be simple to publish, inspect, and debug from the CLI.

## Maintenance Notes

If a message does not arrive:

1. Check the active state:
   ```bash
   ros2 topic echo /placement/channel_state
   ```
2. Check the BT input topic:
   ```bash
   ros2 topic echo /behavior_tree/slave_motion_cmd
   ```
3. Check that the active state exists in that route's `outputs`.
4. Check the output topic:
   ```bash
   ros2 topic echo /cmd_vel
   ```
5. Check that `msg_type` matches both sides.

If the node does not start:

- Check that `config_file` points to a real YAML file.
- Check required fields: `control_topic`, `name`, `msg_type`, `input_topic`, `outputs`.
- Check that `qos_depth` values are positive.

## Test

```bash
colcon build --packages-select logical_channel_switcher --symlink-install
colcon test --packages-select logical_channel_switcher --event-handlers console_direct+
```

## Suggested End-To-End Demo

Create a small `placement_loop_demo` package:

1. Fake BT node publishes states: `track -> place -> restore`.
2. Fake BT publishes Twist commands on `/behavior_tree/slave_motion_cmd`.
3. Fake BT publishes Bool trigger on `/behavior_tree/place_trigger`.
4. Observer subscribes to `/cmd_vel`, `/slave_place_trigger`, and `/slave_restore_cmd_vel`.
5. Test passes if each message appears only in the correct state.

This checks the full logic before the real behavior tree and STM board are ready.
