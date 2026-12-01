cmake_minimum_required(VERSION 3.8)
project(picker_studio_core)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ament_cmake REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(yaml_cpp_vendor REQUIRED)
find_package(yaml-cpp REQUIRED)

add_library(picker_studio_domain
  src/model/passageway_model.cpp
  src/model/route_graph_model.cpp
  src/model/bt_task_model.cpp
  src/model/rfid_binding_model.cpp
  src/model/warehouse_layout_model.cpp
  src/model/setting_definition.cpp
  src/model/control_center_model.cpp
  src/codec/warehouse_layout_codec.cpp
  src/codec/route_graph_geojson_codec.cpp
  src/codec/bt_task_table_codec.cpp
  src/codec/pconfig_private_codec.cpp
  src/codec/launch_config_codec.cpp
  src/codec/yaml_config_document.cpp
  src/codec/ini_config_document.cpp
  src/validator/bt_task_validator.cpp
  src/validator/rfid_binding_validator.cpp
  src/validator/warehouse_layout_validator.cpp
)
target_include_directories(picker_studio_domain PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
target_link_libraries(picker_studio_domain PUBLIC nlohmann_json::nlohmann_json yaml-cpp)

add_library(picker_studio_application
  src/service/bt_task_generation_service.cpp
  src/service/import_service.cpp
  src/service/export_service.cpp
  src/service/config_catalog.cpp
  src/service/settings_repository.cpp
  src/service/settings_repository_document.cpp
  src/service/settings_repository_persistence.cpp
  src/service/control_center_catalog.cpp
  src/service/warehouse_api.cpp
  src/service/project_paths.cpp
)
target_include_directories(picker_studio_application PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
target_link_libraries(picker_studio_application
  PUBLIC picker_studio_domain nlohmann_json::nlohmann_json yaml-cpp
)
ament_target_dependencies(picker_studio_application PUBLIC ament_index_cpp)

install(TARGETS picker_studio_domain picker_studio_application
  EXPORT picker_studio_coreTargets
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
  INCLUDES DESTINATION include
)
install(DIRECTORY include/ DESTINATION include)
install(DIRECTORY config/ DESTINATION share/${PROJECT_NAME}/config)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)

  ament_add_gtest(test_route_graph_geojson_codec test/test_route_graph_geojson_codec.cpp)
  if(TARGET test_route_graph_geojson_codec)
    target_link_libraries(test_route_graph_geojson_codec picker_studio_domain)
  endif()

  ament_add_gtest(test_launch_config_codec test/test_launch_config_codec.cpp)
  if(TARGET test_launch_config_codec)
    target_link_libraries(test_launch_config_codec picker_studio_domain)
  endif()

  ament_add_gtest(test_project_paths test/test_project_paths.cpp)
  if(TARGET test_project_paths)
    target_link_libraries(test_project_paths picker_studio_application)
  endif()

  ament_add_gtest(test_settings_repository test/test_settings_repository.cpp)
  if(TARGET test_settings_repository)
    target_link_libraries(test_settings_repository picker_studio_application)
  endif()

  ament_add_gtest(test_control_center_catalog test/test_control_center_catalog.cpp)
  if(TARGET test_control_center_catalog)
    target_link_libraries(test_control_center_catalog picker_studio_application)
  endif()

  ament_add_gtest(test_warehouse_api test/test_warehouse_api.cpp)
  if(TARGET test_warehouse_api)
    target_link_libraries(test_warehouse_api picker_studio_application)
  endif()

  ament_add_gtest(test_rfid_recovery_export test/test_rfid_recovery_export.cpp)
  if(TARGET test_rfid_recovery_export)
    target_link_libraries(test_rfid_recovery_export picker_studio_application)
  endif()
endif()

ament_export_targets(picker_studio_coreTargets HAS_LIBRARY_TARGET)
ament_export_dependencies(ament_index_cpp nlohmann_json yaml-cpp)
ament_package()
