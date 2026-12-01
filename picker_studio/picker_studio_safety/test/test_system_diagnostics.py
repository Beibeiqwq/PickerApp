"""在独立 DDS 域验证真实诊断节点；不启动驱动、不发送运动指令。"""
import os
import signal
import subprocess
import tempfile
import time
from pathlib import Path

os.environ['ROS_DOMAIN_ID'] = '88'
os.environ['ROS_LOCALHOST_ONLY'] = '1'

import rclpy
from ament_index_python.packages import get_package_prefix
from diagnostic_msgs.msg import DiagnosticArray, DiagnosticStatus
from nav_msgs.msg import OccupancyGrid
from picker_interfaces.action import RoadNetNavigate
from rclpy.action import ActionClient, ActionServer
from rclpy.executors import SingleThreadedExecutor
from rclpy.qos import QoSProfile, DurabilityPolicy
from std_msgs.msg import String


def test_system_diagnostics():
    rclpy.init()
    node = rclpy.create_node('diagnostics_test')
    peer = rclpy.create_node('diagnostics_required_peer')
    executor = SingleThreadedExecutor()
    executor.add_node(node)
    executor.add_node(peer)
    statuses = {}
    aggregated = {}
    node.create_subscription(DiagnosticArray, '/diagnostics',
                             lambda msg: statuses.update({s.name.split(': ')[-1]: s for s in msg.status}), 100)
    node.create_subscription(DiagnosticArray, '/diagnostics_agg',
                             lambda msg: aggregated.update({s.name: s for s in msg.status}), 100)
    map_pub = node.create_publisher(OccupancyGrid, '/map',
                                   QoSProfile(depth=1, durability=DurabilityPolicy.TRANSIENT_LOCAL))
    odom_pub = node.create_publisher(String, '/diagnostics_test_odom', 1)
    action = ActionServer(node, RoadNetNavigate, '/diagnostics_test_route', lambda _: None)
    client = ActionClient(node, RoadNetNavigate, '/diagnostics_test_route')
    grid = OccupancyGrid()
    grid.header.frame_id = 'map'
    grid.info.resolution = 0.05
    grid.info.width = 10
    grid.info.height = 10
    grid.data = [0] * 100
    publish_map = True
    publish_odom = True

    def wait_for(condition, timeout=8.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if publish_map:
                map_pub.publish(grid)
            if publish_odom:
                odom_pub.publish(String(data='heartbeat'))
            executor.spin_once(timeout_sec=0.03)
            if condition():
                return
        raise AssertionError({name: (s.level, s.message) for name, s in statuses.items()})

    def level(name, expected, text=''):
        return name in statuses and statuses[name].level == expected and text in statuses[name].message

    processes = []
    with tempfile.TemporaryDirectory() as directory:
        params = Path(directory) / 'params.yaml'
        params.write_text('''picker_diagnostics:
  ros__parameters:
    diagnostics.updater_period_sec: 0.1
    diagnostics.map_timeout_sec: 0.6
    diagnostics.topic_timeout_sec: 0.4
    diagnostics.required_nodes: ["diagnostics_required_peer"]
    diagnostics.required_topics: ["/map", "/diagnostics_test_odom"]
    diagnostics.required_actions: ["diagnostics_test_route"]
''')
        aggregator_params = Path(directory) / 'aggregator.yaml'
        aggregator_params.write_text('''diagnostic_aggregator:
  ros__parameters:
    pub_rate: 10.0
    system:
      type: diagnostic_aggregator/GenericAnalyzer
      path: System
      contains: ["system/"]
''')
        log_path = Path(directory) / 'diagnostics.log'
        try:
            with log_path.open('w') as output:
                for package, executable, file in [
                    ('picker_studio_safety', 'picker_diagnostics_node', params),
                    ('diagnostic_aggregator', 'aggregator_node', aggregator_params),
                ]:
                    binary = Path(get_package_prefix(package)) / 'lib' / package / executable
                    processes.append(subprocess.Popen(
                        [str(binary), '--ros-args', '--params-file', str(file),
                         '--disable-external-lib-logs', '-r',
                         '__node:=' + ('diagnostic_aggregator' if package == 'diagnostic_aggregator'
                                       else 'picker_diagnostics')], stdout=output, stderr=output))
                wait_for(lambda: level('system/map', DiagnosticStatus.OK) and
                         level('system/graph', DiagnosticStatus.OK))
                wait_for(lambda: any(name.startswith('/System/') and 'map' in name for name in aggregated))
                grid.data = [0]
                wait_for(lambda: level('system/map', DiagnosticStatus.ERROR, '尺寸'))
                grid.data = [101] * 100
                wait_for(lambda: level('system/map', DiagnosticStatus.ERROR, '越界'))
                grid.data = [-1] * 96 + [0] * 4
                wait_for(lambda: level('system/map', DiagnosticStatus.WARN))
                grid.data = [-1] * 100
                wait_for(lambda: level('system/map', DiagnosticStatus.ERROR, '未知'))
                grid.data = [0] * 100
                grid.header.frame_id = 'odom'
                wait_for(lambda: level('system/map', DiagnosticStatus.ERROR, '坐标系'))
                grid.header.frame_id = 'map'
                grid.info.resolution = 0.0
                wait_for(lambda: level('system/map', DiagnosticStatus.ERROR, '分辨率'))
                grid.info.resolution = 0.05
                wait_for(lambda: level('system/map', DiagnosticStatus.OK))
                publish_map = False
                wait_for(lambda: level('system/map', DiagnosticStatus.STALE, '超时'))
                publish_map = True
                wait_for(lambda: level('system/map', DiagnosticStatus.OK))
                publish_odom = False
                wait_for(lambda: level('system/graph', DiagnosticStatus.ERROR, 'data:'))
                publish_odom = True
                wait_for(lambda: level('system/graph', DiagnosticStatus.OK))
                node.destroy_publisher(odom_pub)
                publish_odom = False
                wait_for(lambda: level('system/graph', DiagnosticStatus.ERROR, 'publisher:'))
                executor.remove_node(peer)
                peer.destroy_node()
                peer = None
                wait_for(lambda: level('system/graph', DiagnosticStatus.ERROR, 'node:'))
                action.destroy()
                action = None
                wait_for(lambda: level('system/graph', DiagnosticStatus.ERROR, 'action:'))
                # 连续相同状态不会反复写恢复日志。
                recovered_before = log_path.read_text().count('system/map recovered: 地图完整')
                start = time.monotonic()
                wait_for(lambda: time.monotonic() - start > 0.5)
                assert log_path.read_text().count('system/map recovered: 地图完整') == recovered_before
                assert all(process.poll() is None for process in processes)
        finally:
            for process in processes:
                if process.poll() is None:
                    process.send_signal(signal.SIGINT)
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait()
            if action is not None:
                action.destroy()
            client.destroy()
            executor.shutdown()
            if peer is not None:
                peer.destroy_node()
            node.destroy_node()
            rclpy.shutdown()


def test_gateway_uses_diagnostics_and_preserves_http_fields():
    import json
    import threading
    from http.server import BaseHTTPRequestHandler, HTTPServer
    from diagnostic_msgs.msg import KeyValue

    captured = []

    class Handler(BaseHTTPRequestHandler):
        def do_POST(self):
            captured.append(json.loads(self.rfile.read(int(self.headers['Content-Length']))))
            self.send_response(200)
            self.send_header('Content-Length', '0')
            self.end_headers()

        def log_message(self, *_):
            pass

    server = HTTPServer(('127.0.0.1', 0), Handler)
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    rclpy.init()
    node = rclpy.create_node('gateway_diagnostics_test')
    publisher = node.create_publisher(DiagnosticArray, '/diagnostics', 100)
    names = ['base/' + name + '/driver' for name in ['imu', 'battery', 'encoder', 'steering']]
    names += ['base/lidar', 'arm/claw_tray_range/driver',
              'arm/claw_inner_range/driver', 'arm/claw_metal_detection/driver']
    names += ['system/' + name for name in ['map', 'graph', 'resources']]
    names += ['arm/' + name + '/driver' for name in [
        'neck_arm', 'large_arm', 'middle_arm', 'small_arm', 'axial_arm',
        'claw_arm', 'claw_tray', 'sliding_table']]
    groups = [DiagnosticArray(status=[DiagnosticStatus(
        name='driver: ' + name, hardware_id='picker_robot', level=DiagnosticStatus.OK,
        values=[KeyValue(key='age_sec', value='0.2')])]) for name in names]
    fault = DiagnosticArray(status=[DiagnosticStatus(
        name='driver: base/imu/serial', hardware_id='picker_robot', level=DiagnosticStatus.ERROR)])
    messages = []

    def wait_for(condition, timeout=8.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            for message in messages:
                publisher.publish(message)
            rclpy.spin_once(node, timeout_sec=0.03)
            if captured and condition(captured[-1]['status']):
                return captured[-1]['status']
        raise AssertionError(captured[-1] if captured else 'no HTTP payload')

    binary = Path(get_package_prefix('picker_studio_safety')) / 'lib/picker_studio_safety/picker_status_gateway_node'
    with tempfile.TemporaryFile() as output:
        process = subprocess.Popen([
            str(binary), '--ros-args', '--disable-external-lib-logs',
            '-p', f'backend_url:=http://127.0.0.1:{server.server_port}',
            '-p', 'report_period_ms:=100', '-p', 'diagnostics_timeout_sec:=0.4'],
            stdout=output, stderr=output)
        try:
            wait_for(lambda status: status['overall']['level'] == 'UNKNOWN')
            messages = groups + [fault]
            result = wait_for(lambda status: status['overall']['level'] == 'ERROR' and status['arm']['normal'])
            assert set(['connected', 'updatedAt', 'overall', 'battery', 'devices', 'arm', 'route',
                        'totalWeightKg', 'loadRatePercent', 'weightStable', 'weightOverload',
                        'weightValid']) <= result.keys()
            assert result['arm']['mainArmCount'] == 7
            assert next(d for d in result['devices'] if d['name'] == 'imu')['level'] == 'ERROR'
            assert isinstance(next(d for d in result['devices'] if d['name'] == 'encoder')['timeSinceLastMsgSec'], float)
            fault.status[0].level = DiagnosticStatus.OK
            wait_for(lambda status: status['overall']['level'] == 'OK')
            # 仅系统诊断继续发布，其他发布者停止，不能被系统的 OK 掩盖。
            messages = [group for group in groups if 'system/' in group.status[0].name]
            result = wait_for(lambda status: status['overall']['level'] == 'UNKNOWN' and not status['arm']['normal'])
            assert not result['arm']['serviceAvailable']
            messages = []
            wait_for(lambda status: not status['connected'])
        finally:
            process.send_signal(signal.SIGINT)
            process.wait(timeout=5)
            node.destroy_node()
            rclpy.shutdown()
            server.shutdown()
            server.server_close()
            worker.join(timeout=2)


def test_default_empty_node_list_uses_humble_compatible_yaml():
    rclpy.init()
    node = rclpy.create_node('empty_requirements_test')
    action = ActionServer(node, RoadNetNavigate, "/diagnostics_test_route", lambda _: None)
    graph = []
    node.create_subscription(DiagnosticArray, '/diagnostics',
                             lambda msg: graph.extend(s for s in msg.status if 'system/graph' in s.name), 10)
    with tempfile.TemporaryDirectory() as directory:
        params = Path(directory) / 'empty.yaml'
        params.write_text('''picker_diagnostics:
  ros__parameters:
    diagnostics.updater_period_sec: 0.1
    diagnostics.required_topics: ["/diagnostics"]
    diagnostics.required_actions: ["diagnostics_test_route"]
''')
        binary = Path(get_package_prefix('picker_studio_safety')) / 'lib/picker_studio_safety/picker_diagnostics_node'
        with tempfile.TemporaryFile() as output:
            process = subprocess.Popen([str(binary), '--ros-args', '--params-file', str(params),
                                        '--disable-external-lib-logs'], stdout=output, stderr=output)
            try:
                deadline = time.monotonic() + 5
                while (time.monotonic() < deadline and process.poll() is None and
                       not any(s.level == DiagnosticStatus.OK for s in graph)):
                    rclpy.spin_once(node, timeout_sec=0.1)
                assert any(s.level == DiagnosticStatus.OK for s in graph)
                assert process.poll() is None
            finally:
                if process.poll() is None:
                    process.send_signal(signal.SIGINT)
                process.wait(timeout=5)
                action.destroy()
                node.destroy_node()
                rclpy.shutdown()
