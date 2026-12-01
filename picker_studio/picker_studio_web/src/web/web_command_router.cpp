#include "picker_studio/web/web_command_router.hpp"

#include <array>

namespace picker_studio::web_detail
{

bool isSupportedWebCommand(const std::string_view type)
{
  static constexpr std::array<std::string_view, 36> kCommands = {"cmd_vel",
                                                                 "cmd_stop",
                                                                 "set_initial_pose",
                                                                 "relocalize",
                                                                 "goal",
                                                                 "goal_queue",
                                                                 "route_add_node",
                                                                 "route_add_edge",
                                                                 "route_delete_node",
                                                                 "route_delete_edge",
                                                                 "route_adjust_clearance",
                                                                 "route_save",
                                                                 "virtual_wall_add",
                                                                 "virtual_wall_delete",
                                                                 "virtual_wall_clear",
                                                                 "static_tf_save",
                                                                 "mapping_params_get",
                                                                 "mapping_params_save",
                                                                 "cancel_goal",
                                                                 "task_start",
                                                                 "task_config_get",
                                                                 "task_config_validate",
                                                                 "task_config_save",
                                                                 "bt_task_start",
                                                                 "bt_task_stop",
                                                                 "bt_task_status",
                                                                 "list_maps",
                                                                 "load_map_edit",
                                                                 "save_map_edit",
                                                                 "save_map_edit_virtual_walls",
                                                                 "select_map",
                                                                 "rename_map",
                                                                 "delete_map",
                                                                 "task_stop",
                                                                 "save_map",
                                                                 "serialize_map"};
  for (const auto command : kCommands) {
    if (command == type) {
      return true;
    }
  }
  return false;
}

} // namespace picker_studio::web_detail
