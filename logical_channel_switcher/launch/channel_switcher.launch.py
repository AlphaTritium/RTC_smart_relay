from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    config_file = LaunchConfiguration("config_file")

    return LaunchDescription(
        [
            DeclareLaunchArgument(
                "config_file",
                default_value=PathJoinSubstitution(
                    [
                        FindPackageShare("logical_channel_switcher"),
                        "config",
                        "channel_routes.yaml",
                    ]
                ),
                description="YAML route config for logical channel switching.",
            ),
            Node(
                package="logical_channel_switcher",
                executable="channel_switcher",
                name="logical_channel_switcher",
                output="screen",
                parameters=[{"config_file": config_file}],
            ),
        ]
    )
