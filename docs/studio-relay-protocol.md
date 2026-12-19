# Picker Studio Relay 协议

车端主动连接 `wss://<PickerApp>/api/studio-relay/connect`，请求头携带 `Authorization: Bearer <studio_relay_token>`、`X-Picker-Vehicle-Id` 和 `X-Picker-Relay-Version: 1`。令牌只出现在请求头，不出现在 URL、日志或 Studio 浏览器会话中。

每个二进制 WebSocket 消息由以下字段组成。

| 偏移 | 长度 | 字段 |
| --- | --- | --- |
| 0 | 1 | 协议版本，当前为 `1` |
| 1 | 1 | 帧类型 |
| 2 | 4 | stream id，uint32，大端序 |
| 6 | 变长 | payload |

帧类型为 `OPEN`、`OPEN_OK`、`DATA`、`FIN`、`RST` 和 `PING`，编号分别为 1 到 6。只有云端可以发送 OPEN。OPEN payload 必须为空，车端收到 OPEN 后连接固定目标 `127.0.0.1:18082`，连接成功后发送 OPEN_OK。DATA 携带原始 TCP 数据，允许拆分成多个帧。FIN 表示半关闭，RST 表示强制关闭逻辑流。

车端只能使用 `X-Picker-Vehicle-Id` 对应车辆的中继连接。服务端限制每辆车的逻辑流数量、单帧大小和空闲时间。车端 WebSocket 断开后，所有逻辑流都会关闭。
