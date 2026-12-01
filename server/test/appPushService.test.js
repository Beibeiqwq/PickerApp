import assert from 'node:assert/strict'
import { once } from 'node:events'
import http from 'node:http'
import test from 'node:test'
import express from 'express'
import { pool } from '../src/db.js'
import { signUserToken } from '../src/middleware/auth.js'
import pushRouter from '../src/routes/push.js'
import { runAppPushScan } from '../src/services/appPushService.js'

const message = {
  id: 17,
  user_id: 'user-1',
  vehicle_id: 'vehicle-1',
  message_type: 'vehicle_alert',
  fault_id: 12,
  event_type: 'battery_low',
  event_key: 'battery-1',
  title: '低电量',
  content: '小车电量低',
  app_push_attempts: 0,
  created_at: new Date('2026-01-01T00:00:00Z'),
  notifications_enabled: 1,
  user_status: 'active'
}

function mockQueue(messages, devices = [{ client_id: 'cid-1' }]) {
  const calls = []
  const withLock = (work) => work(async (sql, params) => {
    calls.push({ sql, params })
    if (sql.includes('FROM user_messages m')) return messages
    if (sql.includes('FROM user_push_devices')) return devices
    return { affectedRows: 1 }
  })
  return { withLock, calls }
}

async function listen(server, t) {
  server.listen(0, '127.0.0.1')
  await once(server, 'listening')
  t.after(() => new Promise((resolve) => server.close(resolve)))
  return `http://127.0.0.1:${server.address().port}`
}

test('the scan does not access the database when no webhook is configured', async () => {
  const result = await runAppPushScan(20, {
    webhookUrl: '',
    withLock: () => assert.fail('should not request the scan lock')
  })
  assert.deepEqual(result, { disabled: true, processed: 0 })
})

test('the scan skips messages with no device or with notifications disabled', async () => {
  const { withLock, calls } = mockQueue([message, {
    ...message, id: 18, notifications_enabled: 0
  }], [])
  const result = await runAppPushScan(20, {
    webhookUrl: 'http://unused',
    withLock,
    send: () => assert.fail('should not deliver a skipped message')
  })
  assert.equal(result.skipped, 2)
  assert.equal(calls.filter(({ sql }) => sql.includes('FROM user_push_devices')).length, 1)
  assert.deepEqual(calls.filter(({ sql }) => sql.includes("app_push_status = 'skipped'"))
    .map(({ params }) => params[1]), [17, 18])
})

test('the scan sends device IDs and deep-link payload and records successful delivery', async (t) => {
  const { withLock, calls } = mockQueue([message])
  const webhook = http.createServer(async (req, res) => {
    let raw = ''
    for await (const chunk of req) raw += chunk
    try {
      assert.equal(req.method, 'POST')
      assert.equal(req.headers.authorization, 'Bearer test-token')
      const body = JSON.parse(raw)
      assert.deepEqual(body.cids, ['cid-1'])
      assert.equal(body.title, message.title)
      assert.deepEqual(body.payload, {
        messageId: '17',
        userId: 'user-1',
        type: 'vehicle_alert',
        eventType: 'battery_low',
        eventKey: 'battery-1',
        vehicleId: 'vehicle-1',
        faultId: '12'
      })
      res.writeHead(200, { 'Content-Type': 'application/json' }).end('{"errCode":0}')
    } catch (error) {
      res.writeHead(400).end(error.message)
    }
  })
  const webhookUrl = await listen(webhook, t)
  const result = await runAppPushScan(1, { webhookUrl, authToken: 'test-token', withLock })
  assert.equal(result.sent, 1)
  assert.match(calls.at(-1).sql, /app_push_status = 'sent'/)
  assert.deepEqual(calls.at(-1).params, [17])
})

test('the scan retries provider failures twice and marks the third failure terminal', async () => {
  for (const [priorAttempts, expectedState, delay] of [[0, 'pending', 15], [1, 'pending', 30], [2, 'failed', null]]) {
    const { withLock, calls } = mockQueue([{ ...message, app_push_attempts: priorAttempts }])
    const result = await runAppPushScan(20, {
      webhookUrl: 'http://unused',
      withLock,
      send: async () => { throw new Error('provider rejected message') }
    })
    assert.equal(result[expectedState === 'pending' ? 'retried' : 'failed'], 1)
    assert.deepEqual(calls.at(-1).params, [expectedState, priorAttempts + 1, 'provider rejected message', delay, 17])
  }
})

test('HTTP success with a provider error is retried', async (t) => {
  const { withLock, calls } = mockQueue([message])
  const webhook = http.createServer((req, res) => {
    res.writeHead(200, { 'Content-Type': 'application/json' }).end('{"errCode":123}')
  })
  const webhookUrl = await listen(webhook, t)
  const result = await runAppPushScan(20, { webhookUrl, withLock })
  assert.equal(result.retried, 1)
  assert.match(calls.at(-1).params[2], /123/)
})

test('device routes validate input and scope bindings and status to the authenticated account', async (t) => {
  const user = { id: 'user-1', customer_id: 'customer-1', role: 'user' }
  const token = signUserToken(user)
  const queries = []
  const execute = pool.execute
  pool.execute = async (sql, params) => {
    if (sql.includes('FROM users')) return [[user]]
    queries.push({ sql, params })
    if (sql.includes('SELECT client_id')) return [[{
      client_id: 'cid-1', platform: 'ios', enabled: 1
    }]]
    return [{ affectedRows: 1 }]
  }
  t.after(() => { pool.execute = execute })
  const app = express()
  app.use(express.json())
  app.use('/api/push', pushRouter)
  const url = await listen(http.createServer(app), t)
  const auth = { Authorization: `Bearer ${token}`, 'Content-Type': 'application/json' }
  const post = (endpoint, data) => fetch(`${url}/api/push/${endpoint}`, {
    method: 'POST', headers: auth, body: JSON.stringify(data)
  })
  assert.equal((await fetch(`${url}/api/push/status`)).status, 401)
  assert.equal((await post('register-device', { clientId: 'cid-1', platform: 'h5' })).status, 400)
  const register = await post('register-device', {
    clientId: 'cid-1', platform: 'ios', deviceBrand: 'Brand', userId: 'some-other-user'
  })
  assert.deepEqual(await register.json(), { bound: true, clientId: 'cid-1', platform: 'ios' })
  assert.match(queries[0].sql, /ON DUPLICATE KEY UPDATE/)
  assert.deepEqual(queries[0].params, [user.id, 'cid-1', 'ios', 'Brand', '', ''])

  const status = await fetch(`${url}/api/push/status`, { headers: auth })
  assert.deepEqual((await status.json()).devices, [{ clientId: 'cid-1', platform: 'ios', enabled: true }])
  assert.deepEqual(queries[1].params, [user.id])

  const unregister = await post('unregister-device', { clientId: 'cid-1', userId: 'some-other-user' })
  assert.deepEqual(await unregister.json(), { bound: false })
  assert.match(queries[2].sql, /WHERE user_id = \? AND client_id = \?/)
  assert.deepEqual(queries[2].params, [user.id, 'cid-1'])
})
