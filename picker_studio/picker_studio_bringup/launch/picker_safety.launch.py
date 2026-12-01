import os

from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare

DEFAULT_CONFIG_DIR = os.environ.get(
    'PICKER_CONFIG_ROOT',
    os.path.join(os.environ.get('PICKER_WS', os.getcwd()), 'config'))


def generate_launch_description():
    config_dir = LaunchConfiguration('config_dir')
    params_file = LaunchConfiguration(
        'params_file',
        default=PathJoinSubstitution([
            config_dir, 'picker_studio', 'picker_safety_params.yaml']))
    aggregator_params_file = LaunchConfiguration('aggregator_params_file')
    log_level = LaunchConfiguration('log_level')

    declare_config_dir = DeclareLaunchArgument(
        'config_dir',
        default_value=DEFAULT_CONFIG_DIR,
        description='Configuration directory path',
    )

    declare_params_file = DeclareLaunchArgument(
        'params_file',
        default_value=PathJoinSubstitution([
            config_dir, 'picker_studio', 'picker_safety_params.yaml']),
        description='安全监控与状态上报参数文件路径',
    )

    picker_diagnostics_node = Node(
        package='picker_studio_safety',
        executable='picker_diagnostics_node',
        name='picker_diagnostics',
        output='screen',
        parameters=[params_file],
        arguments=['--ros-args', '--log-level', log_level, '--disable-external-lib-logs'],
    )

    diagnostic_aggregator_node = Node(
        package='diagnostic_aggregator',
        executable='aggregator_node',
        name='diagnostic_aggregator',
        output='screen',
        parameters=[aggregator_params_file],
        arguments=['--ros-args', '--log-level', log_level, '--disable-external-lib-logs'],
    )

    picker_status_gateway_node = Node(
        package='picker_studio_safety',
        executable='picker_status_gateway_node',
        name='picker_status_gateway',
        output='screen',
        parameters=[params_file],
        arguments=['--ros-args', '--log-level', log_level, '--disable-external-lib-logs'],
    )

    picker_warehouse_api_node = Node(
        package='picker_studio_web',
        executable='picker_warehouse_api_node',
        name='picker_warehouse_api',
        output='screen',
        parameters=[params_file],
        arguments=['--ros-args', '--log-level', log_level, '--disable-external-lib-logs'],
    )

    return LaunchDescription([
        DeclareLaunchArgument('log_level', default_value='info'),
        DeclareLaunchArgument(
            'aggregator_params_file',
            default_value=PathJoinSubstitution([
                FindPackageShare('picker_studio_bringup'), 'config',
                'diagnostic_aggregator.yaml'])),
        declare_config_dir,
        declare_params_file,
        picker_diagnostics_node,
        diagnostic_aggregator_node,
        picker_status_gateway_node,
        picker_warehouse_api_node,
    ])
