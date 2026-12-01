cmake_minimum_required(VERSION 3.8)
project(picker_studio_safety)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ament_cmake REQUIRED)
find_package(action_msgs REQUIRED)
find_package(diagnostic_msgs REQUIRED)
find_package(diagnostic_updater REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_action REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(std_msgs REQUIRED)
find_package(picker_interfaces REQUIRED)
find_package(CURL REQUIRED)
find_package(nlohmann_json REQUIRED)

add_executable(picker_diagnostics_node
  src/diagnostics/picker_diagnostics_node.cpp
  src/diagnostics/picker_diagnostics_main.cpp
)
target_include_directories(picker_diagnostics_node PRIVATE include)
ament_target_dependencies(picker_diagnostics_node
  diagnostic_msgs diagnostic_updater nav_msgs rclcpp picker_interfaces)

add_executable(picker_status_gateway_node
  src/safety_guard/status_gateway_node.cpp
  src/safety_guard/status_gateway_main.cpp
)
target_include_directories(picker_status_gateway_node PRIVATE include)
target_link_libraries(picker_status_gateway_node CURL::libcurl nlohmann_json::nlohmann_json)
ament_target_dependencies(picker_status_gateway_node
  action_msgs diagnostic_msgs rclcpp rclcpp_action picker_interfaces sensor_msgs)

install(TARGETS
  picker_diagnostics_node
  picker_status_gateway_node
  DESTINATION lib/${PROJECT_NAME}
)
install(DIRECTORY include/ DESTINATION include)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  find_package(ament_cmake_pytest REQUIRED)
  ament_add_gtest(test_diagnostic_state test/test_diagnostic_state.cpp)
  target_compile_features(test_diagnostic_state PRIVATE cxx_std_17)
  ament_target_dependencies(test_diagnostic_state picker_interfaces diagnostic_msgs)
  ament_add_pytest_test(test_system_diagnostics test/test_system_diagnostics.py TIMEOUT 90)
endif()

ament_package()
