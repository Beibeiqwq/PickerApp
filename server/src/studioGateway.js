import { randomBytes, randomUUID } from 'node:crypto'
import { chmodSync, existsSync, mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs'
import http from 'node:http'
import net, { isIPv4 } from 'node:net'
import { homedir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import express from 'express'
import WebSocket, { WebSocketServer } from 'ws'
import { query } from './db.js'
import { authenticate, requireAdmin } from './middleware/auth.js'
import { asyncHandler } from './utils/asyncHandler.js'
import { createPasswordHash } from './utils/password.js'
import { RelayManager } from './studioRelay.js'

const grantMs = 60_000
const sessionMs = 30 * 60_000
const cookieName = '__Secure-picker_studio'
const maxFrame = 32 * 1024 * 1024
const relayPathDefault = '/api/studio-relay/connect'
const readCommands = new Set([
  'list_maps', 'load_map_edit', 'mapping_params_get', 'task_config_get',
  'task_config_validate', 'bt_task_status', 'studio_status', 'ping'
])
const studioAssets = ['index.html', 'ros_logs.js', 'robot_monitor.js', 'studio_access.js']
const vehiclePath = '/studio/vehicles'

function pagePolicy(nonce, origin, path) {
  return [
    "default-src 'none'", `script-src 'nonce-${nonce}'`, "style-src 'unsafe-inline'",
    'img-src data: blob:', `connect-src ${origin}${path}context ${origin.replace('https:', 'wss:')}${path}ws`,
    "frame-ancestors 'none'",
    "base-uri 'none'", "form-action 'none'"
  ].join('; ')
}

function httpsOrigin(value) {
  const url = new URL(value)
  if (url.protocol !== 'https:' || value !== url.origin) throw new Error('Studio 需要 HTTPS 源站地址')
  return url.origin
}

function privateHost(host) {
  if (!isIPv4(host)) return false
  const [first, second] = host.split('.').map(Number)
  return first === 127 || first === 10 || (first === 172 && second >= 16 && second <= 31) ||
    (first === 192 && second === 168)
}

export function studioConfig(env) {
  if (!env.STUDIO_PUBLIC_ORIGIN) return null
  const origin = httpsOrigin(env.STUDIO_PUBLIC_ORIGIN)
  const appOrigin = httpsOrigin(env.STUDIO_APP_ORIGIN || origin)
  const port = Number(env.STUDIO_GATEWAY_PORT || 8082)
  const relayEnabled = String(env.STUDIO_RELAY_ENABLED || 'false').toLowerCase() === 'true'
  const relayProtocolVersion = Number(env.STUDIO_RELAY_PROTOCOL_VERSION || 1)
  const relayPath = env.STUDIO_RELAY_PATH || relayPathDefault
  const relayMaxStreamsPerVehicle = Number(env.STUDIO_RELAY_MAX_STREAMS_PER_VEHICLE || 8)
  const relayMaxFrameBytes = Number(env.STUDIO_RELAY_MAX_FRAME_BYTES || 65_536)
  const relayIdleTimeoutSeconds = Number(env.STUDIO_RELAY_IDLE_TIMEOUT_SECONDS || 60)
  const remoteTokenDir = resolve(env.STUDIO_REMOTE_TOKEN_DIR || join(homedir(), '.config', 'picker-studio'))
  if (port === Number(env.PORT || 8080)) throw new Error('Studio 网关端口与业务后端冲突')
  const upstreams = new Map()
  for (const [id, upstream] of Object.entries(JSON.parse(env.STUDIO_UPSTREAMS || '{}'))) {
    const mode = upstream?.mode || 'ssh'
    const { host = '127.0.0.1', port, tokenFile, caFile, serverName } = upstream
    if (!/^[\w-]{1,64}$/.test(id) || !['ssh', 'relay'].includes(mode)) {
      throw new Error(`Studio 车辆 ${id} 的上游配置无效`)
    }
    if (mode === 'relay') {
      const token = typeof tokenFile === 'string' && tokenFile
        ? readFileSync(tokenFile, 'utf8').trim()
        : ''
      if (tokenFile && token.length < 32) throw new Error(`Studio 车辆 ${id} 的车端令牌长度不足`)
      upstreams.set(id, { mode, token, tokenFile })
      continue
    }
    if (!privateHost(host) || !Number.isInteger(port) || port < 1 || port > 65535 || typeof tokenFile !== 'string' || !tokenFile) {
      throw new Error(`Studio 车辆 ${id} 的 SSH 上游配置无效`)
    }
    const token = readFileSync(tokenFile, 'utf8').trim()
    if (token.length < 32) throw new Error(`Studio 车辆 ${id} 的车端令牌长度不足`)
    let tls
    if (caFile !== undefined || serverName !== undefined) {
      if (typeof caFile !== 'string' || !caFile || typeof serverName !== 'string' || !serverName) {
        throw new Error(`Studio 车辆 ${id} 的 TLS 需要 CA 证书文件和车端证书名称`)
      }
      tls = { ca: readFileSync(caFile), servername: serverName, rejectUnauthorized: true }
    }
    upstreams.set(id, { mode: 'ssh', host, port, token, tokenFile, tls })
  }
  if (existsSync(remoteTokenDir)) {
    for (const entry of readdirSync(remoteTokenDir, { withFileTypes: true })) {
      const match = /^(\w[\w-]{0,63})\.token$/.exec(entry.name)
      if (!entry.isFile() || !match || upstreams.has(match[1])) continue
      const tokenFile = join(remoteTokenDir, entry.name)
      const token = readFileSync(tokenFile, 'utf8').trim()
      if (token.length < 32) throw new Error(`Studio 车辆 ${match[1]} 的车端令牌长度不足`)
      upstreams.set(match[1], { mode: 'relay', token, tokenFile })
    }
  }
  if (!Number.isInteger(port) || port < 1 || port > 65535 || !Number.isInteger(relayProtocolVersion) || relayProtocolVersion < 1 ||
    !Number.isInteger(relayMaxStreamsPerVehicle) || relayMaxStreamsPerVehicle < 1 ||
    !Number.isInteger(relayMaxFrameBytes) || relayMaxFrameBytes < 1024 ||
    !Number.isInteger(relayIdleTimeoutSeconds) || relayIdleTimeoutSeconds < 1 || !relayPath.startsWith('/')) {
    throw new Error('Studio 网关或中继配置无效')
  }
  const assets = new Map(studioAssets.map((name) => [
    name, readFileSync(new URL(`../studio-web/${name}`, import.meta.url), 'utf8')
  ]))
  return {
    origin, appOrigin, port, upstreams, assets, relayEnabled, relayPath, remoteTokenDir,
    relayProtocolVersion, relayMaxStreamsPerVehicle, relayMaxFrameBytes, relayIdleTimeoutSeconds
  }
}

async function getAuthorizedVehicle(userId, customerId, vehicleId) {
  const [vehicle] = await query(
    `SELECT v.name, v.sn FROM vehicles v
     JOIN users u ON u.customer_id = v.customer_id
     WHERE u.id = ? AND u.customer_id = ? AND u.status = 'active' AND u.role = 'admin'
       AND v.id = ? AND v.status = 'active' LIMIT 1`,
    [userId, customerId, vehicleId]
  )
  return vehicle
}

export function createStudioGateway(settings, {
  authorize = getAuthorizedVehicle,
  audit = console.info,
  relayManager = new RelayManager({
    enabled: settings?.relayEnabled !== false,
    protocolVersion: settings?.relayProtocolVersion || 1,
    maxStreamsPerVehicle: settings?.relayMaxStreamsPerVehicle || 8,
    maxFrameBytes: settings?.relayMaxFrameBytes || 65_536,
    idleTimeoutSeconds: settings?.relayIdleTimeoutSeconds || 60,
    audit
  })
} = {}) {
  const api = express.Router()
  const grants = new Map()
  const sessions = new Map()
  const pathFor = (id) => `${vehiclePath}/${id}/`
  const newKey = () => randomBytes(32).toString('base64url')

  api.get('/vehicles/:vehicleId/studio-relay', authenticate, requireAdmin, asyncHandler(async (req, res) => {
    const vehicle = await query(
      `SELECT v.id, r.status
       FROM vehicles v
       LEFT JOIN vehicle_studio_relay_credentials r ON r.vehicle_id = v.id
       WHERE v.id = ? AND v.customer_id = ? LIMIT 1`,
      [req.params.vehicleId, req.user.customer_id]
    )
    if (vehicle.length === 0) return res.status(404).json({ message: '车辆不存在或无权管理' })
    const snapshot = relayManager.snapshot(req.params.vehicleId)
    res.set('Cache-Control', 'no-store').json({
      configured: Boolean(vehicle[0].status),
      enabled: vehicle[0].status === 'active',
      ...snapshot
    })
  }))

  api.post('/vehicles/:vehicleId/studio-relay', authenticate, requireAdmin, asyncHandler(async (req, res) => {
    const token = String(req.body?.token || '')
    if (token.length < 8 || token.length > 512) return res.status(400).json({ message: '中继令牌长度必须在 8 到 512 个字符之间' })
    const vehicles = await query(
      `SELECT id FROM vehicles WHERE id = ? AND customer_id = ? LIMIT 1`,
      [req.params.vehicleId, req.user.customer_id]
    )
    if (vehicles.length === 0) return res.status(404).json({ message: '车辆不存在或无权管理' })
    await query(
      `INSERT INTO vehicle_studio_relay_credentials (vehicle_id, token_hash, status)
       VALUES (?, ?, 'active')
       ON DUPLICATE KEY UPDATE token_hash = VALUES(token_hash), status = 'active'`,
      [req.params.vehicleId, createPasswordHash(token)]
    )
    relayManager.disconnect(req.params.vehicleId, '中继令牌已轮换')
    res.json({ configured: true, enabled: true })
  }))

  api.post('/vehicles/:vehicleId/studio-relay/disable', authenticate, requireAdmin, asyncHandler(async (req, res) => {
    const result = await query(
      `UPDATE vehicle_studio_relay_credentials r
       JOIN vehicles v ON v.id = r.vehicle_id AND v.customer_id = ?
       SET r.status = 'disabled'
       WHERE r.vehicle_id = ?`,
      [req.user.customer_id, req.params.vehicleId]
    )
    if (result.affectedRows === 0) return res.status(404).json({ message: '中继令牌未配置或车辆无权管理' })
    relayManager.disconnect(req.params.vehicleId, '中继已禁用')
    res.json({ configured: true, enabled: false })
  }))

  api.get('/vehicles/:vehicleId/studio-remote-token', authenticate, requireAdmin, asyncHandler(async (req, res) => {
    const vehicles = await query(
      `SELECT id FROM vehicles WHERE id = ? AND customer_id = ? LIMIT 1`,
      [req.params.vehicleId, req.user.customer_id]
    )
    if (vehicles.length === 0) return res.status(404).json({ message: '车辆不存在或无权管理' })
    const upstream = settings?.upstreams.get(req.params.vehicleId)
    const canCreate = Boolean(settings?.remoteTokenDir && settings.relayEnabled !== false)
    res.set('Cache-Control', 'no-store').json({
      available: Boolean(upstream) || canCreate,
      configured: Boolean(upstream?.token),
      editable: Boolean(upstream?.tokenFile) || canCreate,
      mode: upstream?.mode || (canCreate ? 'relay' : null)
    })
  }))

  api.post('/vehicles/:vehicleId/studio-remote-token', authenticate, requireAdmin, asyncHandler(async (req, res) => {
    const token = String(req.body?.token || '').trim()
    if (token.length < 32 || token.length > 512) {
      return res.status(400).json({ message: '远程令牌长度必须在 32 到 512 个字符之间' })
    }
    const vehicles = await query(
      `SELECT id FROM vehicles WHERE id = ? AND customer_id = ? LIMIT 1`,
      [req.params.vehicleId, req.user.customer_id]
    )
    if (vehicles.length === 0) return res.status(404).json({ message: '车辆不存在或无权管理' })
    if (!settings) return res.status(503).json({ message: '车端控制台尚未启用' })
    let upstream = settings.upstreams.get(req.params.vehicleId)
    if (!upstream) {
      if (!settings.remoteTokenDir || settings.relayEnabled === false) {
        return res.status(503).json({ message: 'Studio Relay 尚未启用' })
      }
      upstream = {
        mode: 'relay',
        token: '',
        tokenFile: join(settings.remoteTokenDir, `${vehicles[0].id}.token`)
      }
    }
    if (!upstream.tokenFile) return res.status(503).json({ message: '该车辆未配置远程令牌文件' })
    mkdirSync(dirname(upstream.tokenFile), { recursive: true, mode: 0o700 })
    writeFileSync(upstream.tokenFile, `${token}\n`, { encoding: 'utf8', mode: 0o600 })
    chmodSync(upstream.tokenFile, 0o600)
    upstream.token = token
    settings.upstreams.set(vehicles[0].id, upstream)
    res.json({ available: true, configured: true, editable: true, mode: upstream.mode })
  }))

  api.post('/vehicles/:vehicleId/studio-session', authenticate, requireAdmin, asyncHandler(async (req, res) => {
    if (!settings) return res.status(503).json({ message: '车端控制台尚未启用' })
    const vehicleId = req.params.vehicleId
    const identity = { userId: req.user.id, customerId: req.user.customer_id, vehicleId }
    if (!await authorize(identity.userId, identity.customerId, vehicleId)) {
      return res.status(403).json({ message: '无权访问该车辆' })
    }
    if (!settings.upstreams.has(vehicleId)) return res.status(404).json({ message: '该车辆尚未配置远程控制台' })
    const code = newKey()
    grants.set(code, { ...identity, expiresAt: Date.now() + grantMs })
    res.set('Cache-Control', 'no-store').json({ url: `${settings.origin}${pathFor(vehicleId)}session`, code })
  }))

  if (!settings) return { api, relayManager }
  const { origin, appOrigin, upstreams, assets } = settings
  const relayPath = settings.relayPath || relayPathDefault
  const studioHost = new URL(origin).host
  const app = express()
  const server = http.createServer(app)
  const wss = new WebSocketServer({
    noServer: true,
    maxPayload: maxFrame,
    perMessageDeflate: { serverNoContextTakeover: true, zlibDeflateOptions: { level: 3 } }
  })
  const relayWss = new WebSocketServer({
    noServer: true,
    maxPayload: settings.relayMaxFrameBytes,
    perMessageDeflate: false
  })
  const cleanup = setInterval(() => {
    for (const entries of [grants, sessions]) {
      for (const [key, item] of entries) if (item.expiresAt <= Date.now()) entries.delete(key)
    }
  }, grantMs)
  cleanup.unref()
  server.once('close', () => {
    clearInterval(cleanup)
    for (const socket of wss.clients) socket.terminate()
    wss.close()
    for (const socket of relayWss.clients) socket.terminate()
    relayWss.close()
    relayManager.close()
  })

  function identify(req, vehicleId) {
    const cookie = (req.headers.cookie || '').split(';').map((part) => part.trim())
      .find((part) => part.startsWith(`${cookieName}=`))
    const session = cookie && sessions.get(cookie.slice(cookieName.length + 1))
    if (session?.vehicleId === vehicleId && session.expiresAt > Date.now()) return session
  }

  async function permitted(session) {
    if (!session || session.expiresAt <= Date.now()) return
    return authorize(session.userId, session.customerId, session.vehicleId)
  }

  app.disable('x-powered-by')
  app.use((req, res, next) => {
    res.set({ 'Cache-Control': 'no-store', 'Referrer-Policy': 'no-referrer',
      'X-Content-Type-Options': 'nosniff', 'X-Frame-Options': 'DENY' })
    if (req.headers.host !== studioHost) return res.sendStatus(404)
    next()
  })

  app.post(`${vehiclePath}/:vehicleId/session`, express.urlencoded({ extended: false, limit: '2kb' }),
    asyncHandler(async (req, res) => {
      if (req.get('origin') !== appOrigin) return res.sendStatus(403)
      const { vehicleId } = req.params
      const code = req.body?.code
      const grant = grants.get(code)
      if (!grant || grant.vehicleId !== vehicleId || !upstreams.has(vehicleId)) return res.sendStatus(403)
      grants.delete(code)
      if (!await permitted(grant)) return res.status(403).send('凭证已失效，请从 PickerApp 重新进入')
      const key = newKey()
      sessions.set(key, { ...grant, expiresAt: Date.now() + sessionMs })
      res.cookie(cookieName, key, { httpOnly: true, secure: true, sameSite: 'strict',
        path: pathFor(vehicleId), maxAge: sessionMs })
      res.redirect(303, pathFor(vehicleId))
    }))

  app.get(/^\/studio\/vehicles\/([\w-]{1,64})\/(.*)$/, asyncHandler(async (req, res) => {
    const vehicleId = req.params[0]
    const asset = req.params[1] || 'index.html'
    if (!upstreams.has(vehicleId) || (!assets.has(asset) && asset !== 'context')) return res.sendStatus(404)
    const vehicle = await permitted(identify(req, vehicleId))
    if (!vehicle) return res.status(403).send('会话已失效，请从 PickerApp 重新进入')
    if (asset === 'context') return res.json({ name: vehicle.name, sn: vehicle.sn })

    const content = assets.get(asset)
    if (asset !== 'index.html') return res.type('application/javascript').send(content)
    const nonce = randomBytes(16).toString('base64')
    res.set('Content-Security-Policy', pagePolicy(nonce, origin, pathFor(vehicleId)))
      .type('html').send(content.replace(/<script(?=[\s>])/gi, `<script nonce="${nonce}"`))
  }))
  app.use((err, req, res, next) => {
    if (res.headersSent) return next(err)
    res.status(err.status || 503).send('暂时无法访问控制台')
  })

  server.on('upgrade', async (req, socket, head) => {
    const reject = () => socket.end('HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n')
    socket.on('error', () => socket.destroy())
    if (req.url?.split('?')[0] === relayPath) {
      const vehicleId = String(req.headers['x-picker-vehicle-id'] || '')
      const version = Number(req.headers['x-picker-relay-version'])
      const authorization = String(req.headers.authorization || '')
      const token = authorization.startsWith('Bearer ') ? authorization.slice(7) : ''
      try {
        if (!/^[\w-]{1,64}$/.test(vehicleId) || !token || !await relayManager.authenticate(vehicleId, token, version)) {
          return socket.end('HTTP/1.1 401 Unauthorized\r\nConnection: close\r\n\r\n')
        }
        relayWss.handleUpgrade(req, socket, head, (car) => relayManager.attach(vehicleId, car))
      } catch (error) {
        audit(JSON.stringify({ event: 'relay_auth_error', ts: new Date().toISOString(), vehicleId, reason: error.message }))
        socket.end('HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\n\r\n')
      }
      return
    }
    const match = /^\/studio\/vehicles\/([\w-]{1,64})\/ws$/.exec(req.url || '')
    if (!match || req.headers.host !== studioHost || req.headers.origin !== origin) return reject()
    const upstream = upstreams.get(match[1])
    const session = identify(req, match[1])
    try {
      if (!upstream || !await permitted(session)) return reject()
      wss.handleUpgrade(req, socket, head, (browser) => bridge(browser, upstream, session))
    } catch {
      reject()
    }
  })

  function bridge(browser, upstream, session) {
    let edge
    let closeRelayEndpoint = () => {}
    const pending = new Map()
    let authenticated = false
    let lastPong = Date.now()
    let checking = false
    let closed = false
    const auditCommand = (command, requestId, result) => audit(JSON.stringify({
      event: 'studio_command', ts: new Date().toISOString(), operator: session.userId,
      vehicleId: session.vehicleId, command, requestId, result
    }))
    const finish = () => {
      if (closed) return
      closed = true
      clearTimeout(authTimeout)
      clearInterval(heartbeat)
      clearInterval(accessCheck)
      for (const [requestId, command] of pending) auditCommand(command, requestId, 'disconnected')
      pending.clear()
      closeRelayEndpoint()
      edge?.terminate()
      if (browser.readyState === WebSocket.OPEN) browser.close(1011, '车端连接已断开')
    }
    const authTimeout = setTimeout(finish, 6_000)
    const heartbeat = setInterval(() => {
      if (Date.now() - lastPong >= 3_000 || session.expiresAt <= Date.now()) return finish()
      browser.ping()
    }, 1_000)
    const accessCheck = setInterval(async () => {
      if (checking) return
      checking = true
      try {
        if (!await permitted(session)) finish()
      } catch {
        finish()
      } finally {
        checking = false
      }
    }, 5_000)
    browser.on('pong', () => {
      lastPong = Date.now()
      if (authenticated && edge?.readyState === WebSocket.OPEN && edge.bufferedAmount <= 64 * 1024) {
        edge.send('{"t":"studio_heartbeat"}')
      }
    })
    browser.on('error', finish)
    browser.on('close', finish)
    const connect = upstream.mode === 'relay'
      ? createRelayEdge(session.vehicleId).then(({ socket, close }) => {
        edge = socket
        closeRelayEndpoint = close
      })
      : Promise.resolve().then(() => {
        const protocol = upstream.tls ? 'wss' : 'ws'
        edge = new WebSocket(`${protocol}://${upstream.host}:${upstream.port}/ws`, {
          handshakeTimeout: 5_000, maxPayload: maxFrame, ...upstream.tls
        })
      })

    connect.then(() => {
      if (closed) return finish()
      edge.on('error', finish)
      edge.on('close', finish)
      const sendAuth = () => edge.send(JSON.stringify({ t: 'auth', token: upstream.token }))
      if (edge.readyState === WebSocket.OPEN) sendAuth()
      else edge.once('open', sendAuth)
      edge.on('message', (data, binary) => {
      if (browser.readyState !== WebSocket.OPEN || browser.bufferedAmount > maxFrame) return finish()
      if (binary) {
        if (authenticated) browser.send(data, { binary: true })
        return
      }
      let message
      try { message = JSON.parse(data) } catch { return finish() }
      if (!message || typeof message !== 'object') return finish()
      if (!authenticated) {
        if (message?.t !== 'auth' || message.ok !== true) return finish()
        authenticated = true
        clearTimeout(authTimeout)
      }
      const command = pending.get(message.request_id)
      if (command) {
        pending.delete(message.request_id)
        auditCommand(command, message.request_id, message.ok === true ? 'accepted' : 'rejected')
      }
      browser.send(data, { binary: false })
      })

      browser.on('message', (data, binary) => {
      if (!authenticated || binary || edge.readyState !== WebSocket.OPEN) return
      if (session.expiresAt <= Date.now() || edge.bufferedAmount > maxFrame) return finish()
      let message
      try { message = JSON.parse(data) } catch { return finish() }
      const command = message?.t
      if (typeof command !== 'string' || command.length > 64 || command === 'auth' || command === 'studio_heartbeat') return finish()
      if (command === 'cmd_vel' && edge.bufferedAmount > 64 * 1024) return finish()
      if (!readCommands.has(command)) {
        if (pending.size >= 128) return finish()
        const requestId = randomUUID()
        pending.set(requestId, command)
        message.request_id = requestId
        auditCommand(command, requestId, 'sent')
      } else {
        delete message.request_id
      }
      edge.send(JSON.stringify(message))
      })
    }).catch((error) => {
      audit(JSON.stringify({ event: 'relay_gateway_error', ts: new Date().toISOString(), vehicleId: session.vehicleId, reason: error.message }))
      finish()
    })
  }

  async function createRelayEdge(vehicleId) {
    let endpoint
    const port = await new Promise((resolve, reject) => {
      const localServer = net.createServer((socket) => {
        if (endpoint?.socket) return socket.destroy()
        endpoint.socket = socket
        socket.setNoDelay(true)
        let stream
        try {
          stream = relayManager.openStream(vehicleId, {
            onData: (data) => { if (!socket.destroyed) socket.write(data) },
            onFin: () => socket.end(),
            onReset: () => socket.destroy(),
            onClose: () => { if (!socket.destroyed) socket.destroy() }
          })
        } catch (error) {
          socket.destroy()
          reject(error)
          return
        }
        endpoint.stream = stream
        const resumeTimer = setInterval(() => {
          if (socket.isPaused() && stream.connection.socket.bufferedAmount <= relayManager.maxFrameBytes) socket.resume()
        }, 50)
        resumeTimer.unref()
        socket.on('data', (data) => {
          try {
            if (!stream.sendData(data)) socket.pause()
          } catch (error) {
            stream.reset(error.message)
          }
        })
        socket.on('end', () => stream.sendFin())
        socket.on('error', () => stream.reset('本地 Studio TCP 连接错误'))
        socket.on('close', () => {
          clearInterval(resumeTimer)
          if (!stream.closed && !stream.localFin && !stream.remoteFin) stream.reset('本地 Studio TCP 连接关闭')
        })
      })
      localServer.once('error', reject)
      localServer.listen(0, '127.0.0.1', () => {
        endpoint = {
          server: localServer,
          close: () => {
            localServer.close()
            endpoint?.socket?.destroy()
            endpoint?.stream?.reset('网关连接已关闭')
          }
        }
        resolve(localServer.address().port)
      })
    })
    const edge = new WebSocket(`ws://127.0.0.1:${port}/ws`, {
      handshakeTimeout: 5_000, maxPayload: maxFrame
    })
    return new Promise((resolve, reject) => {
      const close = () => endpoint?.close()
      edge.once('open', () => resolve({ socket: edge, close }))
      edge.once('error', (error) => { close(); reject(error) })
    })
  }

  return { api, server, relayManager }
}
