cmake_minimum_required(VERSION 3.8)
project(picker_studio_desktop)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

find_package(ament_cmake REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(picker_studio_core REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_action REQUIRED)
find_package(rcl_interfaces REQUIRED)
find_package(action_msgs REQUIRED)
find_package(diagnostic_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(picker_interfaces REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(nav2_msgs REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(slam_toolbox REQUIRED)
find_package(std_msgs REQUIRED)
find_package(std_srvs REQUIRED)
find_package(tf2 REQUIRED)
find_package(tf2_ros REQUIRED)
find_package(Qt5 REQUIRED COMPONENTS Widgets)
find_package(yaml_cpp_vendor REQUIRED)
find_package(yaml-cpp REQUIRED)

set(PICKER_STUDIO_UI_HEADERS
  include/picker_studio/ui/warehouse_scene.hpp
  include/picker_studio/ui/warehouse_graphics_view.hpp
  include/picker_studio/ui/passageway_editor_widget.hpp
  include/picker_studio/ui/route_graph_editor_widget.hpp
  include/picker_studio/ui/bt_task_editor_widget.hpp
  include/picker_studio/ui/nav_controller_tuner_widget.hpp
  include/picker_studio/ui/rfid_binding_editor_widget.hpp
  include/picker_studio/ui/rfid_route_point_debug_widget.hpp
  include/picker_studio/ui/parameter_manager_widget.hpp
  include/picker_studio/ui/launch_config_editor_widget.hpp
  include/picker_studio/ui/main_window.hpp
  include/picker_studio/ui/vehicle_settings_widget.hpp
  include/picker_studio/ui/system_status_widget.hpp
  include/picker_studio/ui/launch_center_widget.hpp
  include/picker_studio/ui/diagnostics_widget.hpp
  include/picker_studio/ui/odom_calibration_widget.hpp
  include/picker_studio/ui/safety_gateway_widget.hpp
  include/picker_studio/ui/ros_adapter.hpp
  include/picker_studio/service/rfid_topic_listener.hpp
)

add_executable(picker_studio
  src/picker_studio_main.cpp
  ${PICKER_STUDIO_UI_HEADERS}
  src/ui/warehouse_scene.cpp
  src/ui/warehouse_graphics_view.cpp
  src/ui/passageway_editor_widget.cpp
  src/ui/route_graph_editor_widget.cpp
  src/ui/bt_task_editor_widget.cpp
  src/ui/nav_controller_tuner_widget.cpp
  src/ui/rfid_binding_editor_widget.cpp
  src/ui/rfid_route_point_debug_widget.cpp
  src/ui/parameter_manager_widget.cpp
  src/ui/launch_config_editor_widget.cpp
  src/ui/main_window.cpp
  src/ui/main_window_file_operations.cpp
  src/ui/main_window_ros.cpp
  src/ui/main_window_workspace.cpp
  src/ui/vehicle_settings_widget.cpp
  src/ui/system_status_widget.cpp
  src/ui/launch_center_widget.cpp
  src/ui/diagnostics_widget.cpp
  src/ui/odom_calibration_widget.cpp
  src/ui/safety_gateway_widget.cpp
  src/ui/ros_adapter.cpp
  src/service/rfid_topic_listener.cpp
  src/service/managed_process_service.cpp
)
target_include_directories(picker_studio PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
target_link_libraries(picker_studio
  picker_studio_core::picker_studio_application
  Qt5::Widgets
  yaml-cpp
)
ament_target_dependencies(picker_studio
  ament_index_cpp
  rclcpp
  rclcpp_action
  rcl_interfaces
  action_msgs
  diagnostic_msgs
  geometry_msgs
  picker_interfaces
  nav_msgs
  nav2_msgs
  sensor_msgs
  slam_toolbox
  std_msgs
  std_srvs
  tf2
  tf2_ros
  yaml_cpp_vendor
)

install(TARGETS picker_studio DESTINATION lib/${PROJECT_NAME})
install(DIRECTORY include/ DESTINATION include)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)

  ament_add_gtest(test_ros_adapter test/test_ros_adapter.cpp src/ui/ros_adapter.cpp)
  if(TARGET test_ros_adapter)
    target_include_directories(test_ros_adapter PRIVATE include)
    ament_target_dependencies(test_ros_adapter rclcpp)
  endif()

  add_executable(test_rfid_route_point_debug
    test/test_rfid_route_point_debug.cpp
    src/ui/rfid_route_point_debug_widget.cpp
    src/ui/ros_adapter.cpp
  )
  target_include_directories(test_rfid_route_point_debug PRIVATE include)
  target_link_libraries(test_rfid_route_point_debug
    picker_studio_core::picker_studio_application Qt5::Widgets yaml-cpp)
  ament_target_dependencies(test_rfid_route_point_debug
    ament_index_cpp rclcpp std_msgs tf2 tf2_ros yaml_cpp_vendor)
  install(TARGETS test_rfid_route_point_debug DESTINATION lib/${PROJECT_NAME})
endif()

ament_package()
