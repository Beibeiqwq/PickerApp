import { verifyPasswordAsync } from './utils/password.js'

export const relayFrameTypes = Object.freeze({
  OPEN: 1,
  OPEN_OK: 2,
  DATA: 3,
  FIN: 4,
  RST: 5,
  PING: 6
})

const frameHeaderBytes = 6

export function encodeRelayFrame(version, type, streamId, payload = Buffer.alloc(0)) {
  const body = Buffer.isBuffer(payload) ? payload : Buffer.from(payload)
  const frame = Buffer.allocUnsafe(frameHeaderBytes + body.length)
  frame.writeUInt8(version, 0)
  frame.writeUInt8(type, 1)
  frame.writeUInt32BE(streamId >>> 0, 2)
  body.copy(frame, frameHeaderBytes)
  return frame
}

export function decodeRelayFrame(data, maxFrameBytes) {
  const frame = Buffer.isBuffer(data) ? data : Buffer.from(data)
  if (frame.length < frameHeaderBytes || frame.length > maxFrameBytes) {
    throw new Error('中继帧大小无效')
  }
  return {
    version: frame.readUInt8(0),
    type: frame.readUInt8(1),
    streamId: frame.readUInt32BE(2),
    payload: frame.subarray(frameHeaderBytes)
  }
}

export class RelayManager {
  constructor({
    enabled = true,
    protocolVersion = 1,
    maxStreamsPerVehicle = 8,
    maxFrameBytes = 65_536,
    idleTimeoutSeconds = 60,
    lookup = defaultLookup,
    audit = console.info,
    clock = () => Date.now()
  } = {}) {
    this.enabled = enabled
    this.protocolVersion = protocolVersion
    this.maxStreamsPerVehicle = maxStreamsPerVehicle
    this.maxFrameBytes = maxFrameBytes
    this.idleTimeoutMs = idleTimeoutSeconds * 1000
    this.lookup = lookup
    this.audit = audit
    this.clock = clock
    this.connections = new Map()
    this.lastStates = new Map()
    this.timer = setInterval(() => this.expireIdleStreams(), 1000)
    this.timer.unref()
  }

  async authenticate(vehicleId, token, version) {
    if (!this.enabled || version !== this.protocolVersion) return false
    const credential = await this.lookup(vehicleId)
    if (!credential || credential.vehicleStatus !== 'active' || credential.status !== 'active') return false
    return verifyPasswordAsync(token, credential.tokenHash)
  }

  attach(vehicleId, socket) {
    const current = this.connections.get(vehicleId)
    if (current) this.disconnect(vehicleId, '新车端连接替换旧连接')
    const connection = {
      vehicleId,
      socket,
      connectedAt: new Date(this.clock()).toISOString(),
      lastHeartbeatAt: new Date(this.clock()).toISOString(),
      disconnectedAt: null,
      disconnectReason: null,
      streams: new Map(),
      nextStreamId: 1,
      heartbeatTimer: null
    }
    this.connections.set(vehicleId, connection)
    this.lastStates.set(vehicleId, {
      online: true,
      connectedAt: connection.connectedAt,
      lastHeartbeatAt: connection.lastHeartbeatAt,
      disconnectedAt: null,
      disconnectReason: null,
      streams: 0
    })
    connection.heartbeatTimer = setInterval(() => {
      try {
        this.sendSocketFrame(connection, relayFrameTypes.PING, 0)
      } catch (error) {
        this.disconnectConnection(connection, error.message)
      }
    }, Math.max(1000, Math.floor(this.idleTimeoutMs / 3)))
    connection.heartbeatTimer.unref()
    socket.on('message', (data, binary) => {
      if (!binary) return this.disconnectConnection(connection, '车端发送了非二进制中继帧')
      try {
        this.handleFrame(connection, data)
      } catch (error) {
        this.auditEvent('relay_protocol_error', vehicleId, error.message)
        this.disconnectConnection(connection, error.message)
      }
    })
    socket.on('error', () => this.disconnectConnection(connection, '车端 WebSocket 错误'))
    socket.on('close', () => this.disconnectConnection(connection, '车端 WebSocket 断开'))
    return connection
  }

  openStream(vehicleId, handlers = {}) {
    const connection = this.connections.get(vehicleId)
    if (!connection || connection.socket.readyState !== 1) throw new Error('车端中继离线')
    if (connection.streams.size >= this.maxStreamsPerVehicle) throw new Error('车端中继逻辑流已达上限')
    let streamId = connection.nextStreamId
    do {
      streamId = streamId >>> 0
      connection.nextStreamId = (streamId + 1) >>> 0 || 1
    } while (connection.streams.has(streamId))
    const stream = {
      id: streamId,
      connection,
      opened: false,
      closed: false,
      localFin: false,
      remoteFin: false,
      lastActivityAt: this.clock(),
      handlers,
      buffered: [],
      bufferedBytes: 0,
      sendData: (payload) => this.sendStreamData(stream, payload),
      sendFin: () => {
        if (stream.localFin || stream.closed) return
        stream.localFin = true
        this.sendStreamFrame(stream, relayFrameTypes.FIN)
        if (stream.remoteFin) this.closeStream(stream, '逻辑流已完成')
      },
      reset: (reason) => this.resetStream(stream, reason)
    }
    stream.ready = new Promise((resolve, reject) => {
      stream.resolveReady = resolve
      stream.rejectReady = reject
    })
    stream.ready.catch(() => {})
    connection.streams.set(streamId, stream)
    try {
      this.sendSocketFrame(connection, relayFrameTypes.OPEN, streamId)
    } catch (error) {
      this.closeStream(stream, error.message)
      throw error
    }
    return stream
  }

  snapshot(vehicleId) {
    const connection = this.connections.get(vehicleId)
    if (!connection) return this.lastStates.get(vehicleId) || {
      online: false, connectedAt: null, lastHeartbeatAt: null, disconnectedAt: null, disconnectReason: null, streams: 0
    }
    return {
      online: true,
      connectedAt: connection.connectedAt,
      lastHeartbeatAt: connection.lastHeartbeatAt,
      disconnectedAt: connection.disconnectedAt,
      disconnectReason: connection.disconnectReason,
      streams: connection.streams.size
    }
  }

  disconnect(vehicleId, reason = '中继连接已关闭') {
    const connection = this.connections.get(vehicleId)
    if (!connection) return
    this.disconnectConnection(connection, reason)
  }

  disconnectConnection(connection, reason) {
    if (this.connections.get(connection.vehicleId) === connection) this.connections.delete(connection.vehicleId)
    if (connection.disconnectedAt) return
    connection.disconnectedAt = new Date(this.clock()).toISOString()
    connection.disconnectReason = reason
    clearInterval(connection.heartbeatTimer)
    for (const stream of [...connection.streams.values()]) this.closeStream(stream, reason)
    if (connection.socket.readyState === 1 || connection.socket.readyState === 0) {
      connection.socket.close(1011, reason.slice(0, 120))
    }
    this.lastStates.set(connection.vehicleId, {
      online: false,
      connectedAt: connection.connectedAt,
      lastHeartbeatAt: connection.lastHeartbeatAt,
      disconnectedAt: connection.disconnectedAt,
      disconnectReason: connection.disconnectReason,
      streams: 0
    })
    this.auditEvent('relay_disconnected', connection.vehicleId, reason)
  }

  close() {
    clearInterval(this.timer)
    for (const vehicleId of this.connections.keys()) this.disconnect(vehicleId, '服务端关闭')
  }

  handleFrame(connection, data) {
    const frame = decodeRelayFrame(data, this.maxFrameBytes)
    if (frame.version !== this.protocolVersion) throw new Error('中继协议版本不支持')
    connection.lastHeartbeatAt = new Date(this.clock()).toISOString()
    if (frame.type === relayFrameTypes.PING) {
      this.sendSocketFrame(connection, relayFrameTypes.PING, frame.streamId, frame.payload)
      return
    }
    if (frame.type === relayFrameTypes.OPEN) throw new Error('车端不能发起逻辑流')
    const stream = connection.streams.get(frame.streamId)
    if (!stream) throw new Error('未知的逻辑流')
    stream.lastActivityAt = this.clock()
    if (frame.type === relayFrameTypes.OPEN_OK) {
      if (stream.opened) throw new Error('逻辑流重复打开')
      stream.opened = true
      stream.resolveReady?.()
      this.flushBuffered(stream)
      stream.handlers.onOpen?.(frame.payload)
      return
    }
    if (frame.type === relayFrameTypes.DATA) {
      if (!stream.opened) throw new Error('逻辑流尚未打开')
      stream.handlers.onData?.(frame.payload)
      return
    }
    if (frame.type === relayFrameTypes.FIN) {
      if (!stream.opened) throw new Error('逻辑流尚未打开')
      stream.remoteFin = true
      stream.handlers.onFin?.()
      if (stream.localFin) this.closeStream(stream, '逻辑流已完成')
      return
    }
    if (frame.type === relayFrameTypes.RST) {
      stream.handlers.onReset?.(frame.payload)
      this.closeStream(stream, '车端重置逻辑流')
      return
    }
    throw new Error('未知的中继帧类型')
  }

  sendStreamData(stream, payload) {
    const body = Buffer.isBuffer(payload) ? payload : Buffer.from(payload)
    if (stream.closed) throw new Error('逻辑流已关闭')
    const maxPayload = this.maxFrameBytes - frameHeaderBytes
    for (let offset = 0; offset < body.length; offset += maxPayload) {
      const chunk = body.subarray(offset, offset + maxPayload)
      if (!stream.opened) {
        stream.buffered.push(chunk)
        stream.bufferedBytes += chunk.length
        if (stream.bufferedBytes > this.maxFrameBytes * 2) throw new Error('逻辑流待发送数据过多')
      } else {
        this.sendSocketFrame(stream.connection, relayFrameTypes.DATA, stream.id, chunk)
      }
    }
    stream.lastActivityAt = this.clock()
    return stream.connection.socket.bufferedAmount <= this.maxFrameBytes
  }

  sendStreamFrame(stream, type, payload = Buffer.alloc(0)) {
    if (stream.closed) return
    this.sendSocketFrame(stream.connection, type, stream.id, payload)
    stream.lastActivityAt = this.clock()
  }

  resetStream(stream, reason = '逻辑流已重置') {
    if (stream.closed) return
    this.auditEvent('relay_stream_reset', stream.connection.vehicleId, reason)
    try { this.sendStreamFrame(stream, relayFrameTypes.RST, Buffer.from(reason.slice(0, 120))) } finally {
      this.closeStream(stream, reason)
    }
  }

  closeStream(stream, reason) {
    if (stream.closed) return
    stream.closed = true
    stream.rejectReady?.(new Error(reason || '逻辑流已关闭'))
    stream.connection.streams.delete(stream.id)
    stream.handlers.onClose?.(reason)
  }

  flushBuffered(stream) {
    const buffered = stream.buffered
    stream.buffered = []
    stream.bufferedBytes = 0
    for (const chunk of buffered) this.sendSocketFrame(stream.connection, relayFrameTypes.DATA, stream.id, chunk)
  }

  sendSocketFrame(connection, type, streamId, payload = Buffer.alloc(0)) {
    const frame = encodeRelayFrame(this.protocolVersion, type, streamId, payload)
    if (connection.socket.readyState !== 1) throw new Error('车端中继已断开')
    if (connection.socket.bufferedAmount > this.maxFrameBytes * 2) throw new Error('车端中继背压超限')
    connection.socket.send(frame, { binary: true })
  }

  expireIdleStreams() {
    const now = this.clock()
    for (const connection of this.connections.values()) {
      if (now - Date.parse(connection.lastHeartbeatAt) > this.idleTimeoutMs * 2) {
        this.disconnect(connection.vehicleId, '车端中继心跳超时')
        continue
      }
      for (const stream of connection.streams.values()) {
        if (now - stream.lastActivityAt > this.idleTimeoutMs) this.resetStream(stream, '逻辑流空闲超时')
      }
    }
  }

  auditEvent(event, vehicleId, reason) {
    this.audit(JSON.stringify({ event, ts: new Date(this.clock()).toISOString(), vehicleId, reason }))
  }
}

async function defaultLookup(vehicleId) {
  const { query } = await import('./db.js')
  const rows = await query(
    `SELECT v.status AS vehicleStatus, r.token_hash AS tokenHash, r.status
     FROM vehicles v
     LEFT JOIN vehicle_studio_relay_credentials r ON r.vehicle_id = v.id
     WHERE v.id = ? LIMIT 1`,
    [vehicleId]
  )
  return rows[0]
}
