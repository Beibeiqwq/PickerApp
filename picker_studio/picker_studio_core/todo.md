# Picker Studio TODO

本文记录对本功能包的静态分析结果，以及建议的处理做法。优先级定义如下：

- **P0**：上线或对外提供服务前必须处理
- **P1**：影响安全性、稳定性或并发正确性，应尽快处理
- **P2**：结构和长期维护改进

## 安全性

### P0：为 Web 控制台和仓库 API 增加安全传输

- [x] **问题**：`web_token` 和 `api_token` 当前通过明文 HTTP/WebSocket 传输，非回环监听时只有 Token，没有 TLS。
- **处理做法**：生产环境使用 HTTPS/WSS，或只允许服务监听回环地址并由带 TLS 的反向代理转发；禁止直接在公网暴露明文端口。
- **位置**：`src/web/picker_web_console_node.cpp`、`src/service/warehouse_api_node.cpp`
- **已处理**：内置 Web 控制台和仓库 API 强制只绑定回环地址；对外访问需由 TLS 反向代理提供 HTTPS/WSS。

### P0：不要把认证密钥作为普通 ROS 参数暴露

- [x] **问题**：`web_token`、`api_token` 通过 `declare_parameter` 注册，可能出现在 ROS 参数查询、命令行参数或进程信息中。
- **处理做法**：从权限为 `0600` 的密钥文件或受限环境变量读取；参数只保留非敏感配置；日志中禁止输出 Token。
- **位置**：`src/web/picker_web_console_node.cpp:691`、`src/service/warehouse_api_node.cpp:42`
- **已处理**：Token 从 `PICKER_WEB_TOKEN_FILE`/`PICKER_API_TOKEN_FILE`（严格 `0600`）或受限环境变量读取，不再注册 ROS 参数，也不写入日志。

### P0：收紧默认认证和 CORS 策略

- [x] **问题**：仓库 API 的空 Token 表示完全放行，并且响应设置 `Access-Control-Allow-Origin: *`。
- **处理做法**：默认生成或强制配置本地 Token；仅允许明确的前端 Origin；对写操作要求认证，避免通配 CORS 搭配 Bearer Token。
- **位置**：`src/service/warehouse_api_node.cpp:69`、`src/service/warehouse_api_node.cpp:121`
- **已处理**：启动时强制配置 API Token；所有请求要求 Bearer Token；通过 `api_allowed_origin` 精确匹配 Origin，移除通配 CORS。

### P1：增加角色权限和高风险操作保护

- [ ] **问题**：同一个 WebSocket Token 同时可以遥控、导航、启动进程、保存配置和删除地图，没有角色区分。
- **处理做法**：至少拆分只读、配置编辑、车辆控制和管理员角色；遥控、导航、地图删除、配置保存需要单独权限和二次确认；记录操作者、时间、命令和结果。
- **位置**：`src/web/picker_web_console_node.cpp:1848`

### P1：限制认证失败和连接资源

- [ ] **问题**：WebSocket Token 校验没有失败次数、IP 限流、连接总数和单客户端命令频率限制。
- **处理做法**：增加认证失败退避、来源限流、最大连接数、每连接消息速率和空闲超时；认证失败立即关闭连接并记录摘要日志。
- **位置**：`src/web/picker_web_console_node.cpp:403`

### P1：限制配置驱动的命令执行能力

- [x] **问题**：控制中心的 `custom_command` 通过 `bash -lc` 执行，配置文件被篡改后可执行任意系统命令。
- **处理做法**：移除任意 Shell 命令入口，改用固定命令白名单和结构化参数；配置文件设置最小权限，并在加载时校验包名、脚本路径和参数。
- **位置**：`src/service/managed_process_service.cpp:101`
- **已处理**：移除 `custom_command` 字段、Shell 拼接和界面编辑入口；仅允许结构化 ROS launch、功能包构建和工作区脚本，加载/启动时校验入口、路径和参数，清单保存并要求 `0600` 权限。

### P1：校验地图资源路径边界

- [x] **问题**：地图 YAML 中的绝对 `image` 路径会被直接读取，地图资源可能越过 `maps` 目录访问任意文件。
- **处理做法**：解析后使用 `canonical()`，确认 PGM、位姿图和虚拟墙文件位于允许的地图根目录；拒绝绝对路径和 `..` 路径，必要时复制资源到地图目录。
- **位置**：`src/web/picker_web_console_node.cpp:252`、`src/web/picker_web_console_node.cpp:2395`
- **已处理**：地图 YAML、PGM、位姿图、路网和虚拟墙资源统一经过规范化路径检查；拒绝绝对路径、`..` 和越过 `maps` 根目录的符号链接。

### P1：限制虚拟墙输入规模

- [x] **问题**：虚拟墙数量、单条长度和总采样点没有统一上限，长墙会导致大量点云采样和高频发布。
- **处理做法**：限制墙数量、单条长度、总长度和总采样点；保存前限制 JSON 文件大小；发布前拒绝超过预算的数据。
- **位置**：`src/web/picker_web_console_node.cpp:1223`、`src/web/picker_web_console_node.cpp:1254`
- **已处理**：统一限制墙数量、单墙长度、总长度、总采样点和 JSON 文件大小，并在加载、添加、批量保存及发布前执行同一预算校验。

## 性能与稳定性

### P1：避免仓库 API 被单个慢连接阻塞

- [ ] **问题**：API 使用单线程同步 `accept`、读请求、文件解析和写响应，一个慢客户端会阻塞全部请求。
- **处理做法**：使用异步 HTTP 或有界线程池；为读写设置超时；限制并发请求数；文件解析和保存放到工作线程，不阻塞接收循环。
- **位置**：`src/service/warehouse_api_node.cpp:76`

### P1：限制 WebSocket 请求大小并管理线程生命周期

- [ ] **问题**：WebSocket HTTP 请求和消息没有明确大小限制；每个连接创建 detached 线程，连接数过多会耗尽线程和文件描述符，停止时还存在对象生命周期风险。
- **处理做法**：设置 HTTP 头、WebSocket 消息和帧大小上限；使用有界线程池或统一 I/O 线程；保存连接线程并在服务停止时优雅 join；增加连接数上限。
- **位置**：`src/web/picker_web_console_node.cpp:577`、`src/web/picker_web_console_node.cpp:583`

### P1：避免广播线程被慢客户端拖住

- [ ] **问题**：广播线程持有 `sessions_mutex_` 时执行同步网络写入，一个慢客户端会阻塞其他客户端和服务停止流程。
- **处理做法**：锁内只复制会话引用，锁外发送；每个会话使用有界发送队列和写超时；队列满时丢弃旧状态帧或断开慢客户端。
- **位置**：`src/web/picker_web_console_node.cpp:639`

### P1：修复锁顺序不一致导致的死锁风险

- [ ] **问题**：部分路径先持有 `map_library_mutex_` 再获取 `route_mutex_`，而快照路径可能先持有 `route_mutex_` 再调用 `selectedMapFile()` 获取 `map_library_mutex_`。
- **处理做法**：统一锁顺序；更推荐先复制地图路径，再分别获取单一锁；禁止持锁调用可能获取其他锁的函数。
- **位置**：`src/web/picker_web_console_node.cpp:1310`、`src/web/picker_web_console_node.cpp:1808`

### P1：统一配置读取缓存和外部变更策略

- [ ] **问题**：任务和路网接口每次读取都会重新解析文件；Web 控制台只在启动或保存后刷新缓存，外部修改可能长期不可见。
- **处理做法**：建立 `ConfigRepository`，缓存解析结果、文件修改时间和内容版本；使用文件监视或定时检查失效；读任务和路网时共享一次导入结果；保存时加版本校验。
- **位置**：`src/service/warehouse_api.cpp:220`、`src/web/picker_web_console_node.cpp:1103`

### P2：减少快照复制和重复序列化

- [ ] **问题**：500 ms 快照中会复制虚拟墙、路网和路径数据，虚拟墙还被读取两次。
- **处理做法**：在锁内复制一次需要的数据；预构造只读 JSON 快照；按 revision 只发送发生变化的字段；避免重复调用 `virtualWallsJson()` 和 `selectedMapFile()`。
- **位置**：`src/web/picker_web_console_node.cpp:1767`、`src/web/picker_web_console_node.cpp:1804`

## 可维护性

### P1：拆分 Web 控制节点职责

- [ ] **问题**：`picker_web_console_node.cpp` 同时负责 HTTP、WebSocket、ROS 订阅、状态快照、地图文件、路网编辑、虚拟墙、任务进程和命令分发，单文件接近 3000 行。
- **处理做法**：按职责拆分为：`WebTransport`、`CommandController`、`VehicleControlService`、`MapService`、`RouteService`、`TaskConfigService` 和 `ConfigRepository`；节点只负责依赖组装和 ROS 生命周期。
- **位置**：`src/web/picker_web_console_node.cpp`

### P1：使用类型化命令和统一响应模型

- [ ] **问题**：WebSocket 通过大量 `if (type == "...")` 分发，字段校验和错误格式容易不一致；HTTP 使用 `success/error`，WebSocket 使用 `ok/message`。
- **处理做法**：建立命令注册表和 JSON schema/结构体解析；统一响应字段为 `request_id`、`ok`、`code`、`message`、`data`；将业务错误与系统错误分开。
- **位置**：`src/web/picker_web_console_node.cpp:1848`

### P1：集中管理工作区路径和 ROS 接口名称

- [ ] **问题**：`PICKER_WS`、默认工作区绝对路径、主题、服务和 Action 名称分散在多个节点中，容易产生不一致。
- **处理做法**：增加共享的路径配置类和 ROS 接口名称配置；统一从参数或 remapping 获取；删除源码中的机器相关绝对路径。
- **位置**：`src/web/picker_web_console_node.cpp:92`、`src/service/warehouse_api_node.cpp:28`、`src/service/settings_repository.cpp:986`

### P1：为配置保存增加并发控制和乐观锁

- [ ] **问题**：多个 WebSocket 客户端可以同时保存任务或路网，`WarehouseApi` 没有版本号、写锁或冲突检测。
- **处理做法**：配置响应返回 `revision`/文件摘要；保存请求必须携带期望版本；版本不一致返回 `409 Conflict`；写入操作使用进程内互斥和原子替换。
- **位置**：`src/service/warehouse_api.cpp:283`、`src/service/warehouse_api.cpp:316`

### P2：补充边界测试和压力测试

- [ ] **问题**：现有测试覆盖编解码和 API 基本行为，但没有认证、超时、并发保存、超大消息、慢客户端和文件路径边界测试。
- **处理做法**：增加 API 集成测试、WebSocket 协议测试、路径边界测试、并发写入测试和限流压力测试；将死锁检测和 ThreadSanitizer 纳入开发检查。
- **位置**：各 `picker_studio_*` 包的 `test/` 目录和 `CMakeLists.txt`

## 向后兼容与 API 版本

### P1：建立 HTTP API 版本演进规则

- [ ] **问题**：当前路径使用 `/api/v1`，但没有字段兼容约束、弃用周期和迁移说明。
- **处理做法**：保持 v1 字段语义稳定；破坏性变更新增 `/api/v2`；只在 v1 增加可选字段；响应增加 `api_version`、`schema_version` 和 `request_id`；记录每次接口变更。
- **位置**：`src/service/warehouse_api.cpp:202`

### P1：为 WebSocket 增加协议版本和能力协商

- [ ] **问题**：WebSocket 认证成功后没有协议版本、客户端版本和能力列表，新增命令或二进制帧格式时无法协商。
- **处理做法**：认证消息增加 `protocol_version`；认证成功返回 `protocol_version`、`capabilities` 和帧格式版本；未知命令返回稳定错误码而不是只返回中文文本。
- **位置**：`src/web/picker_web_console_node.cpp:417`

### P1：为 WebSocket 请求增加关联 ID

- [ ] **问题**：命令响应没有 `request_id`，并发操作或异步地图保存时客户端无法可靠匹配响应。
- **处理做法**：每条命令携带 `request_id`，所有同步和异步结果原样返回；异步任务增加状态事件和终态事件。
- **位置**：`src/web/picker_web_console_node.cpp:428`、`src/web/picker_web_console_node.cpp:2094`

### P1：统一文件和消息 schema 版本

- [ ] **问题**：虚拟墙文件已有 `version: 1`，但路网、任务和二进制帧没有统一的 schema 版本和迁移入口。
- **处理做法**：为任务、路网、地图附属文件和二进制帧定义版本字段；读取旧版本时执行显式迁移；保存前创建备份并记录迁移结果。
- **位置**：`src/web/picker_web_console_node.cpp:1175`、`src/codec/bt_task_table_codec.cpp:71`

### P2：建立 ROS 接口兼容层

- [ ] **问题**：部分主题、服务和 Action 名称硬编码，底层节点改名会直接导致控制台失效。
- **处理做法**：所有名称支持参数和 remapping；兼容期内同时订阅旧、新名称；在状态快照中报告实际连接的接口版本和能力。
- **位置**：`src/web/picker_web_console_node.cpp:697`、`src/safety_guard/picker_node_monitor.cpp:70`

## 建议实施顺序

1. 先完成 TLS/WSS、密钥管理、默认认证、连接和消息限额。
2. 再处理 WebSocket 线程生命周期、慢客户端、API 单线程阻塞和锁顺序。
3. 随后增加权限模型、配置并发版本控制和路径边界检查。
4. 最后拆分 Web 节点，统一响应模型，并建立 v1/v2 和 WebSocket 协议版本策略。
