import os

from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description():
    maps_root = os.environ.get(
        'PICKER_MAPS_ROOT', os.path.join(os.environ.get('PICKER_WS', os.getcwd()), 'map'))
    default_map_file = os.environ.get(
        'PICKER_DEFAULT_MAP_FILE', os.path.join(maps_root, 'a123', 'a123.yaml'))
    return LaunchDescription([
        DeclareLaunchArgument('bind_address', default_value='127.0.0.1'),
        DeclareLaunchArgument('port', default_value='8081'),
        DeclareLaunchArgument('map_topic', default_value='/map'),
        DeclareLaunchArgument('scan_topic', default_value='/scan_filtered'),
        DeclareLaunchArgument('odom_topic', default_value='/picker_car/odom'),
        DeclareLaunchArgument('virtual_wall_topic', default_value='/picker/virtual_walls'),
        DeclareLaunchArgument(
            'global_costmap_clear_service',
            default_value='/global_costmap/clear_entirely_global_costmap'),
        DeclareLaunchArgument(
            'local_costmap_clear_service',
            default_value='/local_costmap/clear_entirely_local_costmap'),
        DeclareLaunchArgument(
            'map_file', default_value=default_map_file),
        DeclareLaunchArgument('localization_method', default_value=os.environ.get(
            'PICKER_STUDIO_LOCALIZATION_METHOD', 'cartographer')),
        Node(
            package='picker_studio_web',
            executable='picker_web_console_node',
            name='picker_web_console',
            output='screen',
            parameters=[{
                'web_bind_address': LaunchConfiguration('bind_address'),
                'web_port': LaunchConfiguration('port'),
                'navigation.default_map_file': LaunchConfiguration('map_file'),
                'navigation.localization_method': LaunchConfiguration('localization_method'),
                'topics.map': LaunchConfiguration('map_topic'),
                'topics.scan': LaunchConfiguration('scan_topic'),
                'topics.odom': LaunchConfiguration('odom_topic'),
                'topics.virtual_walls': LaunchConfiguration('virtual_wall_topic'),
                'costmap.clear_global_service': LaunchConfiguration('global_costmap_clear_service'),
                'costmap.clear_local_service': LaunchConfiguration('local_costmap_clear_service'),
            }],
        ),
    ])
