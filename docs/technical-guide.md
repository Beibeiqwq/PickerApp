# PickerApp 技术文档

## 1. 项目概览

| 子系统 | 路径 | 技术栈 | 核心职责 |
|---|---|---|---|
| 多端前端 | `apps/picker-app/` | uni-app、Vue 3 | 手机与平板 App、微信小程序及 PC Web 共用登录、车辆监控、账户和后台管理。 |
| 后端服务 | `server/` | Node.js、Express、MySQL、JWT、WebSocket | 用户鉴权、车辆/用户/余额管理、状态上报入库、实时状态推送。 |
| 车端安全监控 | `picker_safe_guard/` | ROS2、C++、Qt | 监听外设和机械臂状态，发布/提供 ROS2 健康状态，提供本地 Qt 状态 UI。 |

整体上，前端只直接访问 `server`。`picker_safe_guard` 负责在 ROS2 内部形成车端状态，真正把状态 HTTP 上报到 `server` 的发送方不在当前仓库内，文档中按“外部车端上报模块”处理。

```mermaid
flowchart LR
  App["PickerApp 前端"] -->|HTTP API| Server["server 后端"]
  App -->|WebSocket| Server
  Server -->|读写| MySQL["MySQL"]
  ROS["picker_safe_guard ROS2 监控"] --> External["外部车端上报模块"]
  External -->|POST /api/vehicle-status/report| Server
```

## 2. 启动与配置

| 部分 | 入口/命令 | 关键配置 | 说明 |
|---|---|---|---|
| 前端 | `apps/picker-app/main.js` | `apps/picker-app/config/api.js` | App 和小程序使用远端接口地址，H5 正式构建从当前页面源站推导 HTTP 与 WebSocket 地址。 |
| 页面配置 | `apps/picker-app/pages.json` | `pages.json`、`manifest.json` | 配置 35 条路由和各平台的能力。 |
| 后端 | `npm start`，入口 `server/src/index.js` | `server/src/config.js` | 默认监听 `8080`，数据库默认 `picker_app`，JWT 默认有效期 `7d`。 |
| 建表 | `server/schema.sql` | MySQL | 初始化客户、用户、车辆、状态、密钥、计费、交易记录表。 |
| 创建管理员 | `npm run create-admin` | `ADMIN_USERNAME`、`ADMIN_PASSWORD` | 脚本位于 `server/scripts/createAdmin.js`，会创建客户和管理员账号。 |
| ROS2 节点 | `picker_safe_guard/launch/picker_safe_guard_status.launch.py` | `params_file`、`use_ui` | 启动外设监控、机械臂监控，可选启动 Qt 状态 UI。 |

在 HBuilderX 中打开 `apps/picker-app/`，运行或发行到 Web、微信小程序和 App。微信编译产物可导入微信开发者工具。手机与平板共用原生项目，运行时根据设备类型设置屏幕方向。

| 部署项 | 操作 |
|---|---|
| H5 同域部署 | 在 HBuilderX 发行 Web，生成 `apps/picker-app/unpackage/dist/build/h5/`。后端启动时自动检测该目录，可通过 `WEB_DIST_DIR` 指定其他产物目录。浏览器访问根路径后走 Hash 路由。 |
| App 推送数据库 | 新库使用 `server/schema.sql`。升级已有库时，自动部署脚本会检查并按需执行 `npm run migrate-app-push`。手动部署时，在 `server/` 执行同一命令后再启动新版。迁移前的历史消息保留在站内。 |
| App 离线推送 | 在 DCloud 开通 UniPush 2.0 并使用支持离线推送的 App 包。通过 `APP_PUSH_WEBHOOK_URL` 或 `UNIPUSH_CLOUD_URL` 设置 UniPush 转发端点，按需配置 `APP_PUSH_AUTH_TOKEN`。端点收到包含 `cids`、`title`、`content` 和 `payload` 的 JSON POST，成功时返回 `{"errCode":0}` 或 HTTP 204。未配置端点时，站内消息和微信订阅通道仍可使用。 |

### 2.1 自动部署现网 H5 和后端

从 Windows 运行 [PowerShell 部署入口](../tools/deploy-pickerapp.ps1)。它会打包发行产物和后端代码，上传后运行 [Ubuntu 部署脚本](../tools/deploy-pickerapp.sh)。这套流程适用于已配置 Nginx、MySQL 和 PM2 的现网。

| 检查项 | 要求 |
|---|---|
| Windows | 可运行 `tar.exe`、`ssh.exe` 和 `scp.exe`。脚本默认直连 `ubuntu@175.178.150.204` 的 `22` 端口。首次使用前，核对云服务器 SSH 主机指纹并完成一次登录。 |
| Ubuntu | `ubuntu` 账号可执行 `sudo mysqldump`。PM2 中有一个名为 `picker-status-server` 的应用，工作目录内有有效的 `.env`。后端监听 `8080`，数据库为 `picker_app`。 |
| H5 产物 | 在 HBuilderX 中打开 `apps/picker-app/` 并发行 Web。默认使用 `apps/picker-app/unpackage/dist/build/h5/`，产物根目录应包含 `index.html`。 |

在项目根目录打开 Windows PowerShell 执行发布。SSH 和 `sudo` 提示输入密码时，在终端输入。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\deploy-pickerapp.ps1
```

只生成本地部署包时添加 `-PackageOnly`。如果 HBuilderX 输出到其他目录，用 `-WebDist` 指定 `index.html` 所在目录。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\deploy-pickerapp.ps1 -PackageOnly
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\deploy-pickerapp.ps1 -WebDist .\apps\picker-app\unpackage\dist\build\web
```

| 步骤 | 脚本动作 |
|---|---|
| 1. 准备新版 | 上传到 `~/pickerapp-stage/<发布编号>/`，解包到 `~/picker-robot-server/releases/<发布编号>/`，按锁文件执行 `npm ci --omit=dev`。新版复制当前 PM2 版本的 `.env`，把 `WEB_DIST_DIR` 指向新版 H5，并复用 `~/picker-robot-server/server/uploads/`。 |
| 2. 备份与迁移 | 备份写入 `~/pickerapp-backups/pre-cutover-<发布编号>/picker_app.sql`。缺少 App 推送表、字段或索引时执行迁移。备份和迁移期间旧版继续运行。 |
| 3. 切换与回退 | 用 PM2 切换版本，会有短暂中断。本机 `/health` 和首页 HTML 检查通过后才保存 PM2 配置。切换失败时尝试恢复上一版 PM2 服务，数据库备份留在服务器供恢复。 |
| 4. 公网检查 | 校验证书并请求公网 `/health` 和首页。如果本机检查已通过但公网检查失败，新版仍在运行。此时检查 Nginx、DNS 和证书。 |

发布后打开 [PickerApp H5](https://applet.alzg.cn/)，用现有账号确认车辆列表能读取真实数据。打开正在上报的车辆，在浏览器开发者工具 **网络 → WS** 中确认握手返回 `101 Switching Protocols`，并在 **消息** 页确认收到车辆状态。HTTPS 证书沿用现网 Certbot 的手动 DNS 验证流程续期。

### 2.2 Picker Studio 应用层 WebSocket 中继

Studio Relay 让车端主动连接 PickerApp 的 WSS 接口，云服务器不需要为车辆开放入站端口。服务端配置示例见 `server/.env.example`。`STUDIO_UPSTREAMS` 中的 `mode: "relay"` 使用应用层中继，`mode: "ssh"` 继续使用原有 SSH 上游。

relay 上游中的 `tokenFile` 仍然是车端 Studio 服务使用的 `studio_remote_token`。车端 WSS 使用的 `studio_relay_token` 由管理员接口写入数据库哈希，两者用途不同。

管理员可以在车辆设置中设置或替换 Studio 远程令牌。接口只返回令牌是否已配置，首次保存时会按车辆 UUID 在 `STUDIO_REMOTE_TOKEN_DIR` 中自动创建 `tokenFile`，不会把令牌放入 API 响应或日志。替换后需要同步更新车端 `PICKER_STUDIO_REMOTE_TOKEN_FILE` 指向的文件内容。

管理员在车辆设置中录入或替换中继令牌。服务端只保存 scrypt 哈希，接口和日志不会返回令牌明文。禁用或轮换令牌会立即关闭当前车端连接。

车端连接请求使用以下头部，不要把令牌放在 URL 中。

```text
GET /api/studio-relay/connect
Authorization: Bearer <studio_relay_token>
X-Picker-Vehicle-Id: <vehicle_uuid>
X-Picker-Relay-Version: 1
Upgrade: websocket
```

中继二进制帧为 6 字节头部加 payload。头部依次是协议版本、帧类型和大端 uint32 stream id。帧类型 `1 OPEN`、`2 OPEN_OK`、`3 DATA`、`4 FIN`、`5 RST`、`6 PING`。云端只发送 OPEN，OPEN 不携带目标地址，车端收到后固定连接 `127.0.0.1:18082`。DATA payload 是原始 TCP 字节，车端和云端需要支持拆分、半关闭和背压。

当前 PM2 发布脚本以单个 Node 进程启动 PickerApp。Relay Manager 和 Studio 网关因此位于同一进程，车辆的车端连接与 Studio 逻辑流不会跨进程失效。若部署方式改成多进程，需要把 Relay Manager 迁移到独立 relay 服务或共享消息总线后再启用集群模式。

## 3. 核心运行流程

| 步骤 | 流程 | 涉及文件 |
|---|---|---|
| 1 | App 启动后进入启动页，检查本地 token。 | `apps/picker-app/pages/index/index.vue`、`apps/picker-app/stores/session.js` |
| 2 | 未登录跳转登录页，登录成功后保存 token 和用户信息。 | `apps/picker-app/pages/login/login.vue`、`apps/picker-app/services/authApi.js`、`server/src/routes/auth.js` |
| 3 | 进入车辆列表，后端按用户权限返回可见车辆和统计数据。 | `apps/picker-app/pages/robots/index.vue`、`apps/picker-app/services/vehicleApi.js`、`server/src/routes/vehicles.js` |
| 4 | 车辆详情和实时状态页显示时，拉取状态快照并建立 WebSocket 连接。页面隐藏时关闭连接。 | `apps/picker-app/pages/robots/detail.vue`、`apps/picker-app/services/statusApi.js`、`server/src/ws/statusHub.js` |
| 5 | 车端状态通过外部模块上报到后端，后端校验车辆密钥后写入数据库。 | `server/src/routes/statusReport.js`、`server/src/utils/password.js` |
| 6 | 后端发布最新状态到订阅该车辆的 WebSocket 客户端。 | `server/src/ws/statusHub.js`、`apps/picker-app/services/statusApi.js` |
| 7 | ROS2 监控节点在车端侧形成外设、机械臂、导航状态。 | `picker_safe_guard/src/picker_node_monitor.cpp`、`picker_safe_guard/src/picker_arm_monitor.cpp`、`picker_safe_guard/src/picker_safe_guard_status_ui.cpp` |

```mermaid
sequenceDiagram
  participant U as 用户
  participant A as PickerApp
  participant S as server
  participant D as MySQL
  participant C as 外部车端上报模块

  U->>A: 登录
  A->>S: POST /api/auth/login
  S->>D: 查询用户
  S-->>A: JWT + 用户信息
  A->>S: GET /api/vehicles
  S->>D: 查询车辆和最新状态
  S-->>A: 车辆列表
  A->>S: GET /api/vehicles/:vehicleId/status
  A->>S: WS /ws/vehicles/:vehicleId/status
  C->>S: POST /api/vehicle-status/report
  S->>D: 写 latest 和 logs
  S-->>A: 推送实时状态
```

## 4. 前端结构

| 文件 | 职责 |
|---|---|
| `apps/picker-app/main.js` | uni-app 应用入口，兼容 Vue2/Vue3 挂载方式。 |
| `apps/picker-app/App.vue` | 初始化视口和 App 屏幕方向，注册原生推送监听并管理 Web 站内提醒。 |
| `apps/picker-app/pages.json` | 页面路由、全局导航配置和大屏 rpx 换算。 |
| `apps/picker-app/config/api.js` | 按平台解析后端 HTTP 和 WebSocket 地址。 |
| `apps/picker-app/services/request.js` | 统一封装 `uni.request`，自动添加 `Authorization: Bearer <token>`，401 时清理登录态并回登录页。 |
| `apps/picker-app/stores/session.js` | token、用户信息、本地存储和管理员判断。 |
| `apps/picker-app/utils/status.js` | 状态等级、百分比、秒数、故障位、异常摘要等显示工具。 |
| `apps/picker-app/stores/viewport.js`、`apps/picker-app/components/uxbox/UxShell.vue` | 管理响应式断点、侧边栏、底栏与安全区。 |
| `apps/picker-app/services/pushApi.js` | 微信订阅、App 设备绑定和通知权限。 |
| `apps/picker-app/composables/useVehicleStatus.js` | 在详情和状态页面复用状态快照、实时连接与权限收回处理。 |

## 5. 功能与文件映射

| 功能 | 前端文件 | 前端 API | 后端/ROS2 文件 |
|---|---|---|---|
| 启动跳转 | `apps/picker-app/pages/index/index.vue` | `apps/picker-app/stores/session.js` | 无 |
| 登录 | `apps/picker-app/pages/login/login.vue` | `apps/picker-app/services/authApi.js` | `server/src/routes/auth.js`、`server/src/middleware/auth.js` |
| 注册 | `apps/picker-app/pages/register/index.vue` | `apps/picker-app/services/authApi.js` | `server/src/routes/auth.js`、`server/src/db.js` |
| 车辆列表 | `apps/picker-app/pages/robots/index.vue` | `apps/picker-app/services/vehicleApi.js` | `server/src/routes/vehicles.js` |
| 车辆实时详情 | `apps/picker-app/pages/robots/detail.vue` | `apps/picker-app/services/statusApi.js`、`apps/picker-app/services/vehicleApi.js` | `server/src/routes/vehicles.js`、`server/src/ws/statusHub.js` |
| 个人中心 | `apps/picker-app/pages/profile/index.vue` | `apps/picker-app/services/profileApi.js`、`apps/picker-app/services/authApi.js` | `server/src/routes/me.js`、`server/src/routes/auth.js` |
| 管理员入口 | `apps/picker-app/pages/admin/index.vue` | 无 | `server/src/middleware/auth.js` 的 `requireAdmin` |
| 用户管理 | `apps/picker-app/pages/admin/users.vue` | `apps/picker-app/services/adminApi.js` | `server/src/routes/admin.js` |
| 管理员车辆管理 | `apps/picker-app/pages/admin/vehicles.vue` | `apps/picker-app/services/adminApi.js` | `server/src/routes/admin.js`、`server/src/routes/statusReport.js` |
| 状态上报 | 当前仓库无车端 HTTP 上报实现 | 无 | `server/src/routes/statusReport.js` |
| WebSocket 推送 | `apps/picker-app/services/statusApi.js` | `connectStatusStream()` | `server/src/ws/statusHub.js` |
| 外设健康监控 | 无 | ROS2 topic/service | `picker_safe_guard/src/picker_node_monitor.cpp` |
| 机械臂健康监控 | 无 | ROS2 topic/service | `picker_safe_guard/src/picker_arm_monitor.cpp` |
| Qt 状态 UI | 无 | ROS2 topic/service/action | `picker_safe_guard/src/picker_safe_guard_status_ui.cpp`、`picker_safe_guard/src/picker_safe_guard_status_ui.ui` |

## 6. 后端结构

| 文件 | 职责 |
|---|---|
| `server/src/index.js` | Express 入口，注册 HTTP 路由、错误处理中间件，并挂载 WebSocket。 |
| `server/src/config.js` | 读取端口、JWT、MySQL、App 推送与 H5 产物路径配置。 |
| `server/src/webHosting.js` | 托管 H5 构建，按请求类型在根路径返回网页或 JSON 健康响应。 |
| `server/src/routes/push.js`、`server/src/services/appPushService.js` | 鉴权并管理用户推送设备，扫描站内消息并重试 App 投递。 |
| `server/src/db.js` | MySQL 连接池、普通查询、事务封装。 |
| `server/src/middleware/auth.js` | JWT 签发、登录鉴权、管理员校验、车辆访问权限校验。 |
| `server/src/routes/auth.js` | 登录、注册、获取当前用户、退出登录。 |
| `server/src/routes/me.js` | 个人资料、余额规则、交易记录。 |
| `server/src/routes/vehicles.js` | 用户可见车辆列表、车辆状态快照。 |
| `server/src/routes/admin.js` | 管理员用户管理、车辆管理、车辆密钥、车辆计费、用户余额。 |
| `server/src/routes/statusReport.js` | 车辆状态上报、车辆上报密钥重置。 |
| `server/src/ws/statusHub.js` | WebSocket 鉴权、车辆订阅、状态广播。 |
| `server/src/utils/password.js` | scrypt 密码/密钥哈希与校验。 |
| `server/src/utils/ids.js` | UUID 生成。 |
| `server/src/utils/asyncHandler.js` | Express async 错误转发。 |

## 7. HTTP API 与 WebSocket

| 类型 | 路径 | 权限 | 作用 |
|---|---|---|---|
| GET | `/health` | 无 | 健康检查。 |
| POST | `/api/auth/login` | 无 | 用户登录，返回 JWT。 |
| POST | `/api/auth/register` | 无 | 注册普通用户并登录。 |
| GET | `/api/auth/me` | 用户 | 获取当前登录用户。 |
| POST | `/api/push/register-device` | 用户 | 绑定当前账号的 App 推送设备。 |
| POST | `/api/push/unregister-device` | 用户 | 停用当前账号的指定设备。 |
| GET | `/api/push/status` | 用户 | 查询 App 推送配置和当前账号的绑定设备。 |
| POST | `/api/auth/logout` | 用户 | 退出登录，服务端不维护 token 黑名单。 |
| GET | `/api/me/profile` | 用户 | 获取个人资料和余额。 |
| GET | `/api/me/billing` | 用户 | 获取内部计费说明。 |
| GET | `/api/me/transactions` | 用户 | 获取最近交易记录。 |
| GET | `/api/vehicles` | 用户 | 获取当前用户可见车辆和统计。 |
| GET | `/api/vehicles/:vehicleId/status` | 有车辆权限 | 获取车辆最新状态快照。 |
| POST | `/api/vehicle-status/report` | 车辆密钥 | 上报车辆状态，写库并广播。 |
| POST | `/api/vehicle-status/keys/:vehicleId/reset` | 管理员 | 重置车辆上报密钥。 |
| GET | `/api/admin/users` | 管理员 | 用户列表和绑定车辆。 |
| POST | `/api/admin/users` | 管理员 | 创建用户。 |
| PUT | `/api/admin/users/:userId` | 管理员 | 更新用户资料、角色、状态或密码。 |
| POST | `/api/admin/users/:userId/vehicles` | 管理员 | 绑定用户可访问车辆。 |
| POST | `/api/admin/users/:userId/balance` | 管理员 | 设置用户余额并写交易记录。 |
| GET | `/api/admin/vehicles` | 管理员 | 管理员车辆列表。 |
| POST | `/api/admin/vehicles` | 管理员 | 新增车辆。 |
| PUT | `/api/admin/vehicles/:vehicleId` | 管理员 | 更新车辆名称、备注或状态。 |
| DELETE | `/api/admin/vehicles/:vehicleId` | 管理员 | 删除车辆及级联状态/密钥/绑定数据。 |
| POST | `/api/admin/vehicles/:vehicleId/auth-key` | 管理员 | 设置车辆上报密钥。 |
| GET | `/api/admin/vehicles/:vehicleId/studio-relay` | 管理员 | 查询中继配置和在线状态，不返回令牌。 |
| POST | `/api/admin/vehicles/:vehicleId/studio-relay` | 管理员 | 设置或轮换 Studio Relay 令牌。 |
| POST | `/api/admin/vehicles/:vehicleId/studio-relay/disable` | 管理员 | 禁用 Studio Relay 并断开车端连接。 |
| GET | `/api/admin/vehicles/:vehicleId/studio-remote-token` | 管理员 | 查询 Studio 远程令牌配置状态，不返回令牌。 |
| POST | `/api/admin/vehicles/:vehicleId/studio-remote-token` | 管理员 | 设置或替换 Studio 远程令牌并更新 `tokenFile`。 |
| POST | `/api/admin/vehicles/:vehicleId/billing` | 管理员 | 设置车辆计费规则。 |
| WS | `/ws/vehicles/:vehicleId/status?token=<JWT>` | 有车辆权限 | 订阅车辆实时状态。 |
| WS | `/api/studio-relay/connect` | 车端中继令牌 | 车端主动建立 Studio Relay 连接。 |

## 8. 数据库表

| 表 | 作用 | 主要关联 |
|---|---|---|
| `customers` | 客户/租户。 | `users.customer_id`、`vehicles.customer_id` |
| `users` | 用户账号、角色、余额、资料。 | 关联客户和交易记录。 |
| `vehicles` | 车辆基础信息、状态、最近在线时间。 | 关联客户、状态、密钥、计费和用户绑定。 |
| `user_vehicles` | 普通用户可访问车辆关系。 | `users` + `vehicles` 多对多。 |
| `vehicle_status_latest` | 每辆车最新状态 JSON。 | 车辆详情、车辆列表读取。 |
| `vehicle_status_logs` | 状态上报历史日志。 | 记录每次上报。 |
| `vehicle_auth_keys` | 车辆上报密钥哈希。 | `statusReport` 校验。 |
| `vehicle_studio_relay_credentials` | 车辆 Studio Relay 令牌哈希和启停状态。 | `studioRelay` 连接鉴权。 |
| `vehicle_billing_settings` | 车辆计费模式和金额。 | 车辆列表、管理员车辆管理。 |
| `account_transactions` | 用户余额变化记录。 | 个人中心交易记录。 |
| `user_push_devices` | App 设备 CID、平台和绑定状态。 | `users`、App 推送任务。 |
| `user_messages` | 站内消息、微信推送状态和 App 推送状态。 | 用户、消息中心和推送任务。 |

## 9. 状态数据流

| 阶段 | 输入 | 处理 | 输出 |
|---|---|---|---|
| ROS2 外设监控 | `/scan_filtered`、`/picker_car/imu`、`/picker_car/wheel_value`、`/picker_car/steering_value`、`/picker_car/battery_state` | `PickerNodeMonitor` 统计超时、连续失败、丢包、最大断连、电量等级。 | 发布 `/system_health`，提供 `/get_system_health`。 |
| ROS2 机械臂监控 | `/picker_arm/*` 多个状态 topic | `PickerArmMonitor` 解析故障位、超时、聚合机械臂整体状态。 | 提供 `/get_arm_motor_status`。 |
| Qt 本地 UI | `/system_health`、`/get_arm_motor_status`、导航 action/path | `picker_safe_guard_status_ui` 展示状态、阈值、路径、日志，并可修改 ROS2 参数。 | 本地监控窗口。 |
| 外部车端上报 | 车端整理好的 `status` JSON | `POST /api/vehicle-status/report` 校验 `vehicleId + authKey`。 | 写入 `vehicle_status_latest`、`vehicle_status_logs`，更新 `vehicles.last_online_at`。 |
| App 实时展示 | 后端状态快照和 WebSocket 消息 | `statusApi.normalizeStatus()` 合并默认字段。 | 车辆详情页刷新整体、电池、外设、机械臂、导航状态。 |

## 10. ROS2 监控模块

| 可执行文件 | 源文件 | 功能 |
|---|---|---|
| `picker_node_monitor_node` | `picker_safe_guard/src/picker_node_monitor.cpp`、`picker_safe_guard/src/picker_node_monitor_main.cpp` | 监控激光雷达、IMU、编码器、转向、电池，发布 `SystemHealth`。 |
| `picker_arm_monitor_node` | `picker_safe_guard/src/picker_arm_monitor.cpp`、`picker_safe_guard/src/picker_arm_monitor_main.cpp` | 监控大臂、中臂、小臂、滑台、爪盘、测距等机械臂相关状态。 |
| `picker_safe_guard_status_ui` | `picker_safe_guard/src/picker_safe_guard_status_ui.cpp`、`picker_safe_guard/src/picker_safe_guard_status_ui.ui` | Qt 状态监控界面，读取 ROS2 状态并支持阈值调整。 |

| ROS2 接口 | 名称 | 说明 |
|---|---|---|
| Topic | `/system_health` | 外设健康状态发布。 |
| Service | `/get_system_health` | 获取最近一次外设健康状态。 |
| Service | `/get_arm_motor_status` | 获取机械臂整体和明细状态。 |
| Action | `road_net_navigate` | Qt UI 检查路网导航 action 状态。 |
| Topic | `/picker_car/battery_state` | 电池电量来源。 |
| Topic | `/scan_filtered` | 激光雷达数据来源。 |
| Topic | `/picker_car/imu` | IMU 数据来源。 |
| Topic | `/picker_car/wheel_value` | 编码器数据来源。 |
| Topic | `/picker_car/steering_value` | 转向数据来源。 |
| Topic | `/picker_arm/large_arm_value` | 大臂状态来源。 |
| Topic | `/picker_arm/middle_arm_value` | 中臂状态来源。 |
| Topic | `/picker_arm/small_arm_value` | 小臂状态来源。 |
| Topic | `/picker_arm/small_arm_sliding_table_value` | 小臂滑台状态来源。 |
| Topic | `/picker_arm/claw_tray_value` | 爪盘舵机状态来源。 |
| Topic | `/picker_arm/claw_tray_range` | 爪盘测距状态来源。 |
| Topic | `/picker_arm/claw_inner_range` | 爪内测距状态来源。 |

## 11. 接手开发建议

| 任务 | 优先查看 |
|---|---|
| 改前端接口地址 | `apps/picker-app/config/api.js` |
| 改登录/注册逻辑 | `apps/picker-app/services/authApi.js`、`server/src/routes/auth.js` |
| 改车辆列表字段 | `apps/picker-app/pages/robots/index.vue`、`server/src/routes/vehicles.js` |
| 改车辆详情展示 | `apps/picker-app/pages/robots/detail.vue`、`apps/picker-app/utils/status.js` |
| 改实时状态协议 | `apps/picker-app/services/statusApi.js`、`server/src/routes/statusReport.js`、`server/src/ws/statusHub.js` |
| 改管理员用户管理 | `apps/picker-app/pages/admin/users.vue`、`server/src/routes/admin.js` |
| 改管理员车辆管理 | `apps/picker-app/pages/admin/vehicles.vue`、`server/src/routes/admin.js` |
| 改数据库结构 | `server/schema.sql`，同时检查所有 SQL 查询。 |
| 改外设阈值或状态等级 | `picker_safe_guard/src/picker_node_monitor.cpp` |
| 改机械臂故障解析 | `picker_safe_guard/src/picker_arm_monitor.cpp` |
| 改 Qt 状态界面 | `picker_safe_guard/src/picker_safe_guard_status_ui.cpp`、`picker_safe_guard/src/picker_safe_guard_status_ui.ui` |

## 12. 当前注意点

| 注意点 | 说明 |
|---|---|
| 中文显示存在乱码 | 当前多个源文件中的中文字符串已经呈现乱码，文档按代码结构和语义说明，不尝试修复源文件编码。 |
| 原生验收 | Android/iOS 的方向策略、安全区、通知权限和离线推送需在对应设备与开发者环境联调。 |
| 车端 HTTP 上报不在仓库内 | `server` 已提供上报接口，但从 ROS2 状态到 HTTP 上报的桥接模块未在当前仓库出现。 |
| 后端默认 JWT secret 不适合生产 | `server/src/config.js` 默认 `change-me-in-production`，部署时应通过环境变量设置。 |
| 权限边界在后端 | 前端只做页面跳转和展示，真实权限由 `server/src/middleware/auth.js` 和 SQL 条件控制。 |
