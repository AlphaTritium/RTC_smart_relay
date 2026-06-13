#include <memory>

#include "rclcpp/rclcpp.hpp"

#include "logical_channel_switcher/logical_channel_switcher.hpp"

int main(int argc, char * argv[])
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<logical_channel_switcher::LogicalChannelSwitcher>();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}
