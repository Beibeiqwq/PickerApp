cmake_minimum_required(VERSION 3.8)
project(picker_car_sensor_cpp)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(std_msgs REQUIRED)
find_package(std_srvs REQUIRED)
find_package(picker_interfaces REQUIRED)
find_package(tf2_geometry_msgs REQUIRED)
find_package(tf2 REQUIRED)
find_package(tf2_ros REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(serial REQUIRED)

set(SOURCES
    src/picker_car_sensor.cpp
    src/picker_car_sensor_node.cpp
    # src/sensor/range/car_front_range.cpp
    # src/sensor/range/car_rear_range.cpp
    # src/sensor/range/car_left_front_range.cpp
    src/sensor/range/car_left_rear_range.cpp
    src/sensor/range/hl_las1_range.cpp
    # src/sensor/range/car_right_front_range.cpp
    # src/sensor/range/car_right_rear_range.cpp
    src/sensor/imu/gy_95t.cpp
    src/sensor/imu/a9_imu.cpp
    #src/sensor/imu/jy_901.cpp
    src/sensor/imu/jy_901_serial.cpp
    src/sensor/battery/h56_coulometer.cpp
    src/sensor/remote_control/infrared_knA009.cpp
    src/sensor/weigh/sj101m.cpp
    src/sensor/rfid/yz_uhf_left.cpp
    src/sensor/rfid/yz_uhf_right.cpp
    src/sensor/rfid/rfid_node.cpp
    src/driver/range/dyp_range.cpp
    src/driver/range/hl_las1.cpp
    # src/driver/range/cyd3s2507_range.cpp
    # src/driver/range/vl53_range.cpp
    src/driver/rfid/yz_uhf.cpp
    src/driver/rfid/rfid_modbus.cpp
    # src/../../common/uart/cp_uart.cpp
    src/driver/uart/cp_uart.cpp
    # src/driver/gpio/gpio.c
    src/../../common/config/pconfig.cpp
    src/../../common/config/ini/minIni.c
)

add_executable(picker_car_sensor ${SOURCES})

target_include_directories(picker_car_sensor PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_features(picker_car_sensor PUBLIC c_std_99 cxx_std_17)  # Require C99 and C++17

ament_target_dependencies(
  picker_car_sensor
  rclcpp
  sensor_msgs
  std_msgs
  std_srvs
  picker_interfaces
  geometry_msgs
  tf2
  tf2_ros
  tf2_geometry_msgs
  serial
)

install(TARGETS picker_car_sensor
  DESTINATION lib/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  # the following line skips the linter which checks for copyrights
  # comment the line when a copyright and license is added to all source files
  set(ament_cmake_copyright_FOUND TRUE)
  # the following line skips cpplint (only works in a git repo)
  # comment the line when this package is in a git repo and when
  # a copyright and license is added to all source files
  set(ament_cmake_cpplint_FOUND TRUE)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()
