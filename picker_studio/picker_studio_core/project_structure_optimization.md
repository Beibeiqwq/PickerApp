# 项目结构优化计划

目标：在保持现有 ROS 2 入口和运行行为的前提下，逐步降低配置、构建和业务模块之间的耦合。

## 阶段一：路径与配置治理

- [x] 新增统一路径解析器，支持 `PICKER_WS`、`PICKER_CONFIG_ROOT`、`PICKER_MAPS_ROOT` 和 `PICKER_STUDIO_CONFIG_ROOT`。
- [x] 移除 C++、Python launch 和 systemd 文件中的开发机绝对路径。
- [x] 统一 RFID 恢复点规范文件为 `config/recovery/rfid_recovery_poses.yaml`。
- [x] 包内 `config/recovery/rfid_recovery_poses.yaml` 仅作为规范文件不存在时的兼容回退。
- [x] 将 Web 控制台工作区和 TLS 文件路径放入工作区的 `config/picker_web_console.env`；Token 从 `config/secrets/web_token` 读取。
- [x] 增加路径解析单元测试。
- [x] 增加规范与旧 RFID 文件内容不一致时优先使用规范文件的回归测试。

### 实车工作区目录

以下目录基于 `PICKER_WS`，配置根目录和地图根目录可分别通过 `PICKER_CONFIG_ROOT`、`PICKER_MAPS_ROOT` 指定。

| 用途 | 默认相对路径 |
| --- | --- |
| 地图库 | `map/` |
| Nav2 参数 | `config/navigation/nav2/nav2_params.yaml` |
| 建图与定位 | `config/localization/` |
| 仓库全局路网 | `config/route_planning/roadnet.geojson` |
| 行为树任务 | `config/behavior_tree/picker_bt_main/task_waypoints.yaml` |
| 车辆参数 | `config/vehicle/driver/` |
| 恢复定位 | `config/recovery/` |
| 启动配置与静态 TF | `config/launch/` |

Web 控制台默认地图为 `map/a123/a123.yaml`（可通过 `PICKER_DEFAULT_MAP_FILE` 指定）。选中地图的同目录同名 `.geojson` 用于 Web 路网导航。车端默认定位方式为 Cartographer，可通过 `PICKER_STUDIO_LOCALIZATION_METHOD` 配置启动默认值。`picker_launch/picker_car_roadnet.launch.py` 需要支持所选定位方式对应的启动参数，Cartographer 使用实车版的 `map_file`、`roadnet_file`、`localization_backend`、`localization_map_file` 参数。

## 阶段二：构建边界

- [x] 将模型、编解码器、校验器和应用服务整理为公共 CMake 库。
- [x] 消除 `picker_warehouse_api_node`、`picker_web_console_node` 和测试目标的重复源文件列表。
- [x] 让领域库不依赖 Qt、WebSocket 和 ROS 运行时。

## 阶段三：大文件拆分

- [x] 拆分 `src/web/picker_web_console_node.cpp`：HTTP、WebSocket、命令路由、状态快照、地图、路网和任务进程。
- [x] 拆分 `src/ui/main_window.cpp`：页面组合、文件操作、ROS 适配和工作区会话。
- [x] 拆分 `src/service/settings_repository.cpp`：配置扫描、格式解析、备份和保存。

## 阶段四：接口与测试

- [x] 为 UI 引入 ROS Adapter，避免各 Widget 直接创建 ROS 节点和 Executor。
- [x] 增加 Web 命令路由、路径解析、安装后启动和 ROS 接口映射测试。
- [x] 配置 CI 的格式检查、静态分析和 `colcon build/test`。

## 阶段五：可选的 ROS 包拆分

- [x] 评估并按稳定依赖边界拆分为 `picker_studio_core`、`picker_studio_desktop`、`picker_studio_safety`、`picker_studio_web` 和 `picker_studio_bringup`。
- [x] 将五个独立 ROS 包统一放在 `src/picker_studio/`，并迁移外部 launch、配置和 systemd 引用。
- [x] 移除原单体包；最终目录结构和构建入口记录在工作区 README。
