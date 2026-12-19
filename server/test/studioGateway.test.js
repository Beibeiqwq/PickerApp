import assert from 'node:assert/strict'
import { once } from 'node:events'
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs'
import http from 'node:http'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { test } from 'node:test'
import express from 'express'
import WebSocket, { WebSocketServer } from 'ws'
import { pool } from '../src/db.js'
import { signUserToken } from '../src/middleware/auth.js'
import { createStudioGateway } from '../src/studioGateway.js'

test('Studio binds the grant and sockets to an active administrator and the selected vehicle', async (t) => {
  const admin = { id: 'admin', customer_id: 'owner', role: 'admin' }
  const member = { ...admin, id: 'member', role: 'user' }
  const outsider = { ...admin, id: 'outsider', customer_id: 'other' }
  let enabled = true
  t.mock.method(pool, 'execute', async (sql, params) => {
    if (sql.includes('FROM users')) return [[{ admin, member, outsider }[params[0]]].filter(Boolean)]
    assert.match(sql, /u.role = 'admin'.*v.id = \? AND v.status = 'active'/s)
    return [enabled && params.join('/') === 'admin/owner/car-1' ? [{ name: '测试车', sn: 'SN1' }] : []]
  })

  let edgeHttpRequests = 0
  const edge = http.createServer((req, res) => { edgeHttpRequests++; res.end() })
  const edgeSockets = new WebSocketServer({ server: edge })
  await listen(edge)
  t.after(() => { for (const ws of edgeSockets.clients) ws.terminate(); edge.close() })
  edgeSockets.on('connection', (ws, req) => {
    assert.equal(req.url, '/ws')
    ws.on('message', (data) => {
      const command = JSON.parse(data)
      if (command.t === 'auth') {
        assert.equal(command.token, 'edge-only-token')
        ws.send(JSON.stringify({ t: 'auth', ok: true, client: 'web-1' }))
        ws.send(Buffer.from([0, 1, 255]))
      } else if (command.t === 'delete_map') {
        assert.notEqual(command.request_id, 'browser-id')
        ws.send(JSON.stringify({ t: 'result', ok: false, request_id: command.request_id }))
      }
    })
  })

  const records = []
  const origin = 'https://app.example.test'
  const assetNames = ['index.html', 'studio_access.js', 'ros_logs.js', 'robot_monitor.js']
  const assets = new Map(assetNames.map((name) => [name, readFileSync(new URL(
    `../../picker_studio/picker_studio_web/web/${name}`, import.meta.url), 'utf8')]))
  const upstream = { host: '127.0.0.1', port: edge.address().port, token: 'edge-only-token' }
  const { api, server } = createStudioGateway({
    origin, appOrigin: origin, assets, upstreams: new Map([['car-1', upstream], ['car-2', upstream]])
  }, { audit: (record) => records.push(JSON.parse(record)) })
  const app = express()
  app.use('/api/admin', api)
  const auth = http.createServer(app)
  const [authUrl, studioUrl] = await Promise.all([listen(auth), listen(server)])
  t.after(() => { auth.close(); server.close() })

  function issue(user, id) {
    return fetch(`${authUrl}/api/admin/vehicles/${id}/studio-session`, {
      method: 'POST', headers: { Authorization: 'Bearer ' + signUserToken(user) }
    })
  }
  function redeem(code, id = 'car-1', source = origin) {
    return studioRequest(studioUrl + `/studio/vehicles/${id}/session`, {
      method: 'POST', headers: { Host: new URL(origin).host, Origin: source,
        'Content-Type': 'application/x-www-form-urlencoded' },
      body: new URLSearchParams({ code }).toString()
    })
  }
  assert.equal((await issue(member, 'car-1')).status, 403)
  assert.equal((await issue(outsider, 'car-1')).status, 403)
  const grant = await (await issue(admin, 'car-1')).json()
  const path = '/studio/vehicles/car-1/'
  assert.equal(grant.url, origin + path + 'session')
  assert.equal((await redeem(grant.code, 'car-2')).status, 403)
  assert.equal((await redeem(grant.code, 'car-1', 'https://other.example.test')).status, 403)
  const session = await redeem(grant.code)
  assert.equal(session.status, 303)
  assert.equal(session.headers.get('location'), path)
  const setCookie = session.headers.get('set-cookie')
  assert.match(setCookie, /Max-Age=1800; Path=\/studio\/vehicles\/car-1\//)
  assert.match(setCookie, /HttpOnly; Secure; SameSite=Strict/)
  const headers = { Host: new URL(origin).host, Cookie: setCookie.split(';')[0] }
  assert.equal((await redeem(grant.code)).status, 403)
  assert.equal((await studioRequest(studioUrl + '/studio/vehicles/car-2/', { headers })).status, 403)
  assert.equal((await studioRequest(studioUrl + '/vehicles/car-1/', { headers })).status, 404)
  const page = await studioRequest(studioUrl + path, { headers })
  assert.equal(page.status, 200)
  const policy = page.headers.get('content-security-policy')
  const [, nonce] = /script-src 'nonce-([^']+)';/.exec(policy)
  const html = await page.text()
  assert.match(html, /<script nonce="[^"]+" src="studio_access\.js">/)
  assert.equal(html.replaceAll(` nonce="${nonce}"`, ''), assets.get('index.html'))
  const assetPath = studioUrl + path + 'studio_access.js'
  assert.equal((await studioRequest(assetPath, { headers: { Host: headers.Host } })).status, 403)
  assert.equal(await (await studioRequest(assetPath, { headers })).text(), assets.get('studio_access.js'))
  assert.equal(edgeHttpRequests, 0)

  const wsUrl = studioUrl.replace('http:', 'ws:') + path + 'ws'
  const denied = new WebSocket(wsUrl, { headers, origin: 'https://other.example.test' })
  await once(denied, 'error').then(([error]) => assert.match(error.message, /403/))
  const browser = new WebSocket(wsUrl, { headers, origin })
  t.after(() => browser.terminate())
  const received = []
  const completed = new Promise((resolve, reject) => {
    browser.on('error', reject)
    browser.on('message', (data, binary) => {
      if (binary) {
        received.push([...data])
        browser.send(JSON.stringify({ t: 'delete_map', request_id: 'browser-id' }))
      } else {
        const message = JSON.parse(data)
        received.push(message)
        if (message.t === 'result') resolve()
      }
    })
  })
  await completed
  assert.equal(browser.extensions, 'permessage-deflate')
  assert.deepEqual(received[0], { t: 'auth', ok: true, client: 'web-1' })
  assert.deepEqual(received[1], [0, 1, 255])
  assert.deepEqual(records.map(({ operator, vehicleId, command, result }) => [operator, vehicleId, command, result]), [
    ['admin', 'car-1', 'delete_map', 'sent'], ['admin', 'car-1', 'delete_map', 'rejected']
  ])
  enabled = false
  assert.equal((await studioRequest(studioUrl + path + 'context', { headers })).status, 403)
})

test('admin can update the Studio remote token without receiving its plaintext', async (t) => {
  const admin = { id: 'admin', customer_id: 'owner', role: 'admin' }
  const directory = mkdtempSync(join(tmpdir(), 'picker-studio-'))
  const tokenFile = join(directory, 'vehicle.token')
  const oldToken = 'old-remote-token-abcdefghijklmnopqrstuvwxyz'
  const newToken = 'new-remote-token-abcdefghijklmnopqrstuvwxyz'
  writeFileSync(tokenFile, `${oldToken}\n`, 'utf8')
  t.mock.method(pool, 'execute', async (sql, params) => {
    if (sql.includes('FROM users')) return [[admin]]
    if (sql.includes('SELECT id FROM vehicles')) return params[0] === 'car-1' ? [[{ id: 'car-1' }]] : [[]]
    throw new Error(`unexpected database query: ${sql}`)
  })

  const manager = { close() {} }
  const { api } = createStudioGateway({
    origin: 'https://app.example.test',
    appOrigin: 'https://app.example.test',
    assets: new Map(),
    upstreams: new Map([['car-1', { mode: 'relay', token: oldToken, tokenFile }]])
  }, { relayManager: manager })
  const app = express()
  app.use(express.json())
  app.use('/api/admin', api)
  const server = http.createServer(app)
  const url = await listen(server)
  t.after(() => {
    server.close()
    rmSync(directory, { recursive: true, force: true })
  })

  const auth = { Authorization: `Bearer ${signUserToken(admin)}` }
  const status = await fetch(`${url}/api/admin/vehicles/car-1/studio-remote-token`, { headers: auth })
  assert.deepEqual(await status.json(), { available: true, configured: true, editable: true, mode: 'relay' })

  const response = await fetch(`${url}/api/admin/vehicles/car-1/studio-remote-token`, {
    method: 'POST',
    headers: { ...auth, 'Content-Type': 'application/json' },
    body: JSON.stringify({ token: newToken })
  })
  const body = await response.text()
  assert.equal(response.status, 200)
  assert.doesNotMatch(body, new RegExp(newToken))
  assert.equal(readFileSync(tokenFile, 'utf8'), `${newToken}\n`)
})

test('admin can create a relay upstream and token file on first remote-token save', async (t) => {
  const admin = { id: 'admin', customer_id: 'owner', role: 'admin' }
  const directory = mkdtempSync(join(tmpdir(), 'picker-studio-auto-'))
  const token = 'auto-remote-token-abcdefghijklmnopqrstuvwxyz'
  t.mock.method(pool, 'execute', async (sql, params) => {
    if (sql.includes('FROM users')) return [[admin]]
    if (sql.includes('SELECT id FROM vehicles')) return params[0] === 'car-1' ? [[{ id: 'car-1' }]] : [[]]
    throw new Error(`unexpected database query: ${sql}`)
  })

  const settings = {
    origin: 'https://app.example.test',
    appOrigin: 'https://app.example.test',
    assets: new Map(),
    remoteTokenDir: directory,
    upstreams: new Map()
  }
  const { api } = createStudioGateway(settings, { relayManager: { close() {} } })
  const app = express()
  app.use(express.json())
  app.use('/api/admin', api)
  const server = http.createServer(app)
  const url = await listen(server)
  t.after(() => {
    server.close()
    rmSync(directory, { recursive: true, force: true })
  })

  const auth = { Authorization: `Bearer ${signUserToken(admin)}` }
  const status = await fetch(`${url}/api/admin/vehicles/car-1/studio-remote-token`, { headers: auth })
  assert.deepEqual(await status.json(), { available: true, configured: false, editable: true, mode: 'relay' })

  const response = await fetch(`${url}/api/admin/vehicles/car-1/studio-remote-token`, {
    method: 'POST',
    headers: { ...auth, 'Content-Type': 'application/json' },
    body: JSON.stringify({ token })
  })
  assert.equal(response.status, 200)
  assert.equal(readFileSync(join(directory, 'car-1.token'), 'utf8'), `${token}\n`)
  assert.deepEqual(settings.upstreams.get('car-1'), {
    mode: 'relay',
    token,
    tokenFile: join(directory, 'car-1.token')
  })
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
      try {
        const chunks = []
        for await (const chunk of response) chunks.push(chunk)
        resolve(new Response(Buffer.concat(chunks), { headers: response.headers, status: response.statusCode }))
      } catch (error) {
        reject(error)
      }
    })
    request.on('error', reject)
    request.end(body)
  })
}
