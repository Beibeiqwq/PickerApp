import { randomBytes, randomUUID } from 'node:crypto'
import { readFileSync } from 'node:fs'
import http from 'node:http'
import { isIPv4 } from 'node:net'
import express from 'express'
import WebSocket, { WebSocketServer } from 'ws'
import { query } from './db.js'
import { authenticate, requireAdmin } from './middleware/auth.js'
import { asyncHandler } from './utils/asyncHandler.js'

const grantMs = 60_000
const sessionMs = 30 * 60_000
const cookieName = '__Secure-picker_studio'
const maxFrame = 32 * 1024 * 1024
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
  if (port === Number(env.PORT || 8080)) throw new Error('Studio 网关端口与业务后端冲突')
  const upstreams = new Map()
  for (const [id, upstream] of Object.entries(JSON.parse(env.STUDIO_UPSTREAMS || '{}'))) {
    const { host = '127.0.0.1', port, tokenFile, caFile, serverName } = upstream
    if (!/^[\w-]{1,64}$/.test(id) || !privateHost(host) || !Number.isInteger(port) || port < 1 || port > 65535) {
      throw new Error(`Studio 车辆 ${id} 的 Spleen 映射无效`)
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
    upstreams.set(id, { host, port, token, tls })
  }
  if (!Number.isInteger(port) || port < 1 || port > 65535) throw new Error('Studio 网关端口无效')
  const assets = new Map(studioAssets.map((name) => [
    name, readFileSync(new URL(`../studio-web/${name}`, import.meta.url), 'utf8')
  ]))
  return { origin, appOrigin, port, upstreams, assets }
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

export function createStudioGateway(settings, { authorize = getAuthorizedVehicle, audit = console.info } = {}) {
  const api = express.Router()
  const grants = new Map()
  const sessions = new Map()
  const pathFor = (id) => `${vehiclePath}/${id}/`
  const newKey = () => randomBytes(32).toString('base64url')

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

  if (!settings) return { api }
  const { origin, appOrigin, upstreams, assets } = settings
  const studioHost = new URL(origin).host
  const app = express()
  const server = http.createServer(app)
  const wss = new WebSocketServer({
    noServer: true,
    maxPayload: maxFrame,
    perMessageDeflate: { serverNoContextTakeover: true, zlibDeflateOptions: { level: 3 } }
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
    const protocol = upstream.tls ? 'wss' : 'ws'
    const edge = new WebSocket(`${protocol}://${upstream.host}:${upstream.port}/ws`, {
      handshakeTimeout: 5_000, maxPayload: maxFrame, ...upstream.tls
    })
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
      edge.terminate()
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
      if (authenticated && edge.readyState === WebSocket.OPEN && edge.bufferedAmount <= 64 * 1024) {
        edge.send('{"t":"studio_heartbeat"}')
      }
    })
    for (const socket of [browser, edge]) {
      socket.on('error', finish)
      socket.on('close', finish)
    }

    edge.on('open', () => edge.send(JSON.stringify({ t: 'auth', token: upstream.token })))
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
  }

  return { api, server }
}
