cmake_minimum_required(VERSION 3.8)
project(picker_studio_web)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ament_cmake REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(action_msgs REQUIRED)
find_package(builtin_interfaces REQUIRED)
find_package(diagnostic_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(nav2_msgs REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(picker_interfaces REQUIRED)
find_package(picker_studio_core REQUIRED)
find_package(rcl_interfaces REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_action REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(std_srvs REQUIRED)
find_package(slam_toolbox REQUIRED)
find_package(tf2 REQUIRED)
find_package(tf2_ros REQUIRED)
find_package(Threads REQUIRED)
find_package(Boost REQUIRED)
find_package(yaml_cpp_vendor REQUIRED)

add_executable(picker_warehouse_api_node src/service/warehouse_api_node.cpp)
target_include_directories(picker_warehouse_api_node PRIVATE include ${Boost_INCLUDE_DIRS})
target_compile_definitions(picker_warehouse_api_node PRIVATE BOOST_ERROR_CODE_HEADER_ONLY)
target_link_libraries(picker_warehouse_api_node
  picker_studio_core::picker_studio_application
  Threads::Threads
  ${Boost_LIBRARIES}
)
ament_target_dependencies(picker_warehouse_api_node rclcpp picker_interfaces yaml_cpp_vendor)

add_executable(picker_web_console_node
  src/web/picker_web_console_main.cpp
  src/web/picker_web_console_node.cpp
  src/web/picker_web_console_protocol.cpp
  src/web/picker_web_console_server.cpp
  src/web/picker_web_console_snapshot.cpp
  src/web/picker_web_console_commands.cpp
  src/web/picker_web_console_maps.cpp
  src/web/picker_web_console_route_graph.cpp
  src/web/picker_web_console_tasks.cpp
  src/web/navigation_launch.cpp
  src/web/picker_web_console_static_tf.cpp
  src/web/picker_web_console_mapping_params.cpp
  src/web/mapping_params_config.cpp
  src/web/static_tf_config.cpp
  src/web/web_command_router.cpp
)
target_include_directories(picker_web_console_node PRIVATE include ${Boost_INCLUDE_DIRS})
target_compile_definitions(picker_web_console_node PRIVATE BOOST_ERROR_CODE_HEADER_ONLY)
target_link_libraries(picker_web_console_node
  picker_studio_core::picker_studio_application
  nlohmann_json::nlohmann_json
  ${Boost_LIBRARIES}
)
ament_target_dependencies(picker_web_console_node
  ament_index_cpp
  action_msgs
  builtin_interfaces
  diagnostic_msgs
  geometry_msgs
  nav_msgs
  nav2_msgs
  picker_interfaces
  rcl_interfaces
  rclcpp
  rclcpp_action
  sensor_msgs
  std_srvs
  slam_toolbox
  tf2
  tf2_ros
  yaml_cpp_vendor
)

install(TARGETS picker_warehouse_api_node picker_web_console_node DESTINATION lib/${PROJECT_NAME})
install(DIRECTORY include/ DESTINATION include)
install(DIRECTORY web/ DESTINATION share/${PROJECT_NAME}/web)
install(DIRECTORY systemd/ DESTINATION share/${PROJECT_NAME}/systemd)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)

  ament_add_gtest(test_web_command_router
    test/test_web_command_router.cpp
    src/web/web_command_router.cpp
  )
  if(TARGET test_web_command_router)
    target_include_directories(test_web_command_router PRIVATE include)
  endif()

  ament_add_gtest(test_navigation_launch
    test/test_navigation_launch.cpp
    src/web/navigation_launch.cpp
  )
  if(TARGET test_navigation_launch)
    target_include_directories(test_navigation_launch PRIVATE src/web)
  endif()

  ament_add_gtest(test_ros_log_buffer
    test/test_ros_log_buffer.cpp
  )
  if(TARGET test_ros_log_buffer)
    target_include_directories(test_ros_log_buffer PRIVATE src/web)
    target_link_libraries(test_ros_log_buffer nlohmann_json::nlohmann_json)
    ament_target_dependencies(test_ros_log_buffer rcl_interfaces)
  endif()

  ament_add_gtest(test_installation_layout test/test_installation_layout.cpp)
  if(TARGET test_installation_layout)
    ament_target_dependencies(test_installation_layout ament_index_cpp)
  endif()

  ament_add_gtest(test_static_tf_config
    test/test_static_tf_config.cpp
    src/web/static_tf_config.cpp
  )
  if(TARGET test_static_tf_config)
    target_include_directories(test_static_tf_config PRIVATE src/web)
    target_link_libraries(test_static_tf_config nlohmann_json::nlohmann_json)
    ament_target_dependencies(test_static_tf_config yaml_cpp_vendor)
  endif()
endif()

ament_package()
