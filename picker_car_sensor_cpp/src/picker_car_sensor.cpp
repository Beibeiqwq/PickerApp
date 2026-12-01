#include "picker_car_sensor_node.hpp"

int main(int argc, char ** argv)
{
  // 初始化ROS2客户端
  rclcpp::init(argc, argv);

  // 调用spain函数，并传入节点对象指针
  rclcpp::spin(std::make_shared<PickerCarSensorNode>());

  // 资源释放
  rclcpp::shutdown();

  return 0;
}
