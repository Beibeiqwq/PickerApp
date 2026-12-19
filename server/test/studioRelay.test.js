import assert from 'node:assert/strict'
import { once } from 'node:events'
import { EventEmitter } from 'node:events'
import http from 'node:http'
import net from 'node:net'
import { readFileSync } from 'node:fs'
import { test } from 'node:test'
import express from 'express'
import WebSocket, { WebSocketServer } from 'ws'
import { pool } from '../src/db.js'
import { signUserToken } from '../src/middleware/auth.js'
import { RelayManager, decodeRelayFrame, encodeRelayFrame, relayFrameTypes } from '../src/studioRelay.js'
import { createStudioGateway } from '../src/studioGateway.js'
import { createPasswordHash } from '../src/utils/password.js'

test('relay authenticates the vehicle and forwards Studio WebSocket traffic through a fixed TCP target', async (t) => {
  const admin = { id: 'admin', customer_id: 'owner', role: 'admin' }
  t.mock.method(pool, 'execute', async (sql) => {
    if (sql.includes('FROM users')) return [[admin]]
    throw new Error(`unexpected database query: ${sql}`)
  })

  const remoteToken = 'remote-studio-token-abcdefghijklmnopqrstuvwxyz'
  const relayToken = 'relay-token-abcdefghijklmnopqrstuvwxyz-1234'
  const assets = new Map(['index.html', 'studio_access.js', 'ros_logs.js', 'robot_monitor.js'].map((name) => [
    name, readFileSync(new URL(`../../picker_studio/picker_studio_web/web/${name}`, import.meta.url), 'utf8')
  ]))
  const target = http.createServer()
  const targetWss = new WebSocketServer({ server: target })
  targetWss.on('connection', (socket) => {
    socket.on('message', (data, binary) => {
      if (binary) return
      const message = JSON.parse(data)
      if (message.t === 'auth') {
        assert.equal(message.token, remoteToken)
        socket.send(JSON.stringify({ t: 'auth', ok: true, client: 'relay-target' }))
        socket.send(Buffer.from([7, 8, 9]))
      }
      if (message.t === 'delete_map') socket.send(JSON.stringify({ t: 'result', ok: true, request_id: message.request_id }))
    })
  })
  await listen(target)

  const lookup = async (vehicleId) => vehicleId === 'car-1'
    ? { vehicleStatus: 'active', status: 'active', tokenHash: createPasswordHash(relayToken) }
    : null
  const manager = new RelayManager({ lookup, maxFrameBytes: 65_536, idleTimeoutSeconds: 60 })
  const { api, server } = createStudioGateway({
    origin: 'https://app.example.test',
    appOrigin: 'https://app.example.test',
    relayEnabled: true,
    relayPath: '/api/studio-relay/connect',
    relayMaxFrameBytes: 65_536,
    upstreams: new Map([['car-1', { mode: 'relay', token: remoteToken }]]),
    assets
  }, {
    authorize: async (userId, customerId, vehicleId) =>
      userId === admin.id && customerId === admin.customer_id && vehicleId === 'car-1'
        ? { name: '测试车', sn: 'SN1' }
        : null,
    relayManager: manager
  })
  const auth = http.createServer(express().use('/api/admin', api))
  const [authUrl, studioUrl] = await Promise.all([listen(auth), listen(server)])
  let car
  let browser
  let second
  const targetConnections = new Map()
  t.after(() => {
    manager.close()
    car?.terminate()
    browser?.terminate()
    second?.terminate()
    for (const socket of targetConnections.values()) socket.destroy()
    for (const socket of targetWss.clients) socket.terminate()
    targetWss.close()
    target.close()
    auth.close()
    server.close()
  })

  car = new WebSocket(studioUrl.replace('http:', 'ws:') + '/api/studio-relay/connect', {
    headers: {
      Authorization: `Bearer ${relayToken}`,
      'X-Picker-Vehicle-Id': 'car-1',
      'X-Picker-Relay-Version': '1'
    }
  })
  car.on('message', (data, binary) => {
    assert.equal(binary, true)
    const frame = decodeRelayFrame(data, 65_536)
    if (frame.type === relayFrameTypes.OPEN) {
      const socket = net.connect(target.address().port, '127.0.0.1', () => {
        targetConnections.set(frame.streamId, socket)
        car.send(encodeRelayFrame(1, relayFrameTypes.OPEN_OK, frame.streamId))
      })
      socket.on('data', (chunk) => car.send(encodeRelayFrame(1, relayFrameTypes.DATA, frame.streamId, chunk)))
      socket.on('end', () => car.send(encodeRelayFrame(1, relayFrameTypes.FIN, frame.streamId)))
      socket.on('error', () => car.send(encodeRelayFrame(1, relayFrameTypes.RST, frame.streamId)))
    } else if (frame.type === relayFrameTypes.DATA) {
      targetConnections.get(frame.streamId)?.write(frame.payload)
    } else if (frame.type === relayFrameTypes.FIN) {
      targetConnections.get(frame.streamId)?.end()
    } else if (frame.type === relayFrameTypes.RST) {
      targetConnections.get(frame.streamId)?.destroy()
    }
  })
  await once(car, 'open')

  const invalid = new WebSocket(studioUrl.replace('http:', 'ws:') + '/api/studio-relay/connect', {
    headers: {
      Authorization: 'Bearer invalid-token',
      'X-Picker-Vehicle-Id': 'car-1',
      'X-Picker-Relay-Version': '1'
    }
  })
  await once(invalid, 'error').then(([error]) => assert.match(error.message, /401/))
  const unknown = new WebSocket(studioUrl.replace('http:', 'ws:') + '/api/studio-relay/connect', {
    headers: {
      Authorization: `Bearer ${relayToken}`,
      'X-Picker-Vehicle-Id': 'missing',
      'X-Picker-Relay-Version': '1'
    }
  })
  await once(unknown, 'error').then(([error]) => assert.match(error.message, /401/))

  const grantResponse = await fetch(`${authUrl}/api/admin/vehicles/car-1/studio-session`, {
    method: 'POST', headers: { Authorization: `Bearer ${signUserToken(admin)}` }
  })
  const grant = await grantResponse.json()
  const session = await studioRequest(studioUrl + '/studio/vehicles/car-1/session', {
    method: 'POST',
    headers: { Host: 'app.example.test', Origin: 'https://app.example.test', 'Content-Type': 'application/x-www-form-urlencoded' },
    body: new URLSearchParams({ code: grant.code }).toString()
  })
  const cookie = session.headers.get('set-cookie').split(';')[0]
  const page = await studioRequest(studioUrl + '/studio/vehicles/car-1/', {
    headers: { Host: 'app.example.test', Cookie: cookie }
  })
  assert.equal(page.status, 200)
  assert.match(await page.text(), /studio_access\.js/)
  browser = new WebSocket(studioUrl.replace('http:', 'ws:') + '/studio/vehicles/car-1/ws', {
    headers: { Host: 'app.example.test', Cookie: cookie },
    origin: 'https://app.example.test'
  })
  const received = []
  const complete = new Promise((resolve, reject) => {
    browser.on('error', reject)
    browser.on('message', (data, binary) => {
      received.push(binary ? [...data] : JSON.parse(data))
      if (!binary && JSON.parse(data).t === 'auth') browser.send(JSON.stringify({ t: 'delete_map' }))
      if (!binary && JSON.parse(data).t === 'result') resolve()
    })
  })
  await complete
  assert.deepEqual(received[0], { t: 'auth', ok: true, client: 'relay-target' })
  assert.deepEqual(received[1], [7, 8, 9])
  assert.deepEqual(received[2].t, 'result')

  second = new WebSocket(studioUrl.replace('http:', 'ws:') + '/api/studio-relay/connect', {
    headers: {
      Authorization: `Bearer ${relayToken}`,
      'X-Picker-Vehicle-Id': 'car-1',
      'X-Picker-Relay-Version': '1'
    }
  })
  await once(second, 'open')
  await once(car, 'close')
  browser.terminate()
  second.terminate()
})

test('relay token administration stores only a hash and reports connection state without the token', async (t) => {
  const admin = { id: 'admin', customer_id: 'owner', role: 'admin' }
  let storedHash = ''
  let disabled = false
  t.mock.method(pool, 'execute', async (sql, params) => {
    if (sql.includes('FROM users')) return [[admin]]
    if (sql.includes('SELECT id FROM vehicles')) return [[{ id: params[0] }]]
    if (sql.includes('INSERT INTO vehicle_studio_relay_credentials')) {
      storedHash = params[1]
      return [{ affectedRows: 1 }]
    }
    if (sql.includes('SELECT v.id, r.status')) return [[{ id: 'car-1', status: disabled ? 'disabled' : 'active' }]]
    if (sql.includes('UPDATE vehicle_studio_relay_credentials')) {
      disabled = true
      return [{ affectedRows: 1 }]
    }
    throw new Error(`unexpected database query: ${sql}`)
  })
  const manager = new RelayManager()
  const { api } = createStudioGateway(null, { relayManager: manager })
  const app = express()
  app.use(express.json())
  app.use('/api/admin', api)
  const server = http.createServer(app)
  const url = await listen(server)
  t.after(() => { manager.close(); server.close() })

  const token = 'relay-secret-1234'
  const response = await fetch(`${url}/api/admin/vehicles/car-1/studio-relay`, {
    method: 'POST',
    headers: { Authorization: `Bearer ${signUserToken(admin)}`, 'Content-Type': 'application/json' },
    body: JSON.stringify({ token })
  })
  const body = await response.text()
  assert.equal(response.status, 200)
  assert.doesNotMatch(body, new RegExp(token))
  assert.match(storedHash, /^scrypt\$/)
  assert.notEqual(storedHash, token)

  const status = await fetch(`${url}/api/admin/vehicles/car-1/studio-relay`, {
    headers: { Authorization: `Bearer ${signUserToken(admin)}` }
  })
  assert.deepEqual(await status.json(), {
    configured: true,
    enabled: true,
    online: false,
    connectedAt: null,
    lastHeartbeatAt: null,
    disconnectedAt: null,
    disconnectReason: null,
    streams: 0
  })

  const disabledResponse = await fetch(`${url}/api/admin/vehicles/car-1/studio-relay/disable`, {
    method: 'POST', headers: { Authorization: `Bearer ${signUserToken(admin)}` }
  })
  assert.deepEqual(await disabledResponse.json(), { configured: true, enabled: false })
})

test('relay frames split DATA and preserve FIN/RST stream control', () => {
  const socket = new EventEmitter()
  socket.readyState = 1
  socket.bufferedAmount = 0
  socket.sent = []
  socket.send = (frame) => socket.sent.push(decodeRelayFrame(frame, 65_536))
  socket.close = () => {}
  const manager = new RelayManager({ maxFrameBytes: 65_536, idleTimeoutSeconds: 60 })
  const connection = manager.attach('car-1', socket)
  const stream = manager.openStream('car-1')
  socket.emit('message', encodeRelayFrame(1, relayFrameTypes.OPEN_OK, stream.id), true)
  stream.sendData(Buffer.alloc(70_000, 1))
  assert.equal(socket.sent[0].type, relayFrameTypes.OPEN)
  assert.equal(socket.sent[1].type, relayFrameTypes.DATA)
  assert.equal(socket.sent[2].type, relayFrameTypes.DATA)
  assert.equal(socket.sent[1].payload.length, 65_530)
  assert.equal(socket.sent[2].payload.length, 4_470)
  stream.sendFin()
  assert.equal(socket.sent.at(-1).type, relayFrameTypes.FIN)
  socket.emit('message', encodeRelayFrame(1, relayFrameTypes.RST, stream.id), true)
  assert.equal(stream.closed, true)
  manager.close()
  assert.equal(connection.vehicleId, 'car-1')
})

async function listen(server) {
  server.listen(0, '127.0.0.1')
  await once(server, 'listening')
  return `http://127.0.0.1:${server.address().port}`
}

function studioRequest(url, { body, headers, method = 'GET' }) {
  return new Promise((resolve, reject) => {
    if (body) headers = { ...headers, 'Content-Length': Buffer.byteLength(body) }
    const request = http.request(url, { headers, method }, async (response) => {
      const chunks = []
      for await (const chunk of response) chunks.push(chunk)
      resolve(new Response(Buffer.concat(chunks), { headers: response.headers, status: response.statusCode }))
    })
    request.on('error', reject)
    request.end(body)
  })
}
