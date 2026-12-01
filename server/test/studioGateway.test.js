import assert from 'node:assert/strict'
import { once } from 'node:events'
import { readFileSync } from 'node:fs'
import http from 'node:http'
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
