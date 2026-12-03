import assert from 'node:assert/strict'
import { once } from 'node:events'
import http from 'node:http'
import test from 'node:test'
import express from 'express'
import WebSocket from 'ws'
import { pool } from '../src/db.js'
import { signUserToken } from '../src/middleware/auth.js'
import adminRouter from '../src/routes/admin.js'
import businessRouter from '../src/routes/business.js'
import meRouter from '../src/routes/me.js'
import vehicleRouter from '../src/routes/vehicles.js'
import { publishVehicleStatus, setupStatusWebSocket } from '../src/ws/statusHub.js'

test('车辆绑定码仅由本客户管理员发放，重发后旧码失效且现有车辆引用继续可用', async (t) => {
  const admin = { id: 'a', role: 'admin', customer_id: 'tenant' }
  const user = { ...admin, id: 'u', role: 'user' }
  const otherUser = { ...user, id: 'u2' }
  const outside = { ...admin, id: 'a2', customer_id: 'outside' }
  const outsideUser = { ...user, id: 'u3', customer_id: 'outside' }
  const accounts = [admin, user, otherUser, outside, outsideUser]
  const vehicle = {
    id: '99999999-2222-4444-8888-999999999999',
    public_id: 'v_0123456789abcdeffedcba9876543210',
    customer_id: admin.customer_id,
    name: '测试小车',
    sn: 'SN001',
    binding_code: null,
    status: 'active'
  }
  let owner
  let leaseExpiresAt = null
  let selfLeaseEditing = true
  const reportedStatus = {
    connected: true,
    updatedAt: new Date().toISOString(),
    vehicleId: vehicle.id,
    vehicle_id: vehicle.id,
    devices: [{ source: vehicle.id }]
  }

  const execute = async (sql, params = []) => {
    const [first, second, third] = params
    if (sql.includes('FROM users')) return [accounts.filter(({ id }) => id === first)]
    if (sql.includes('UPDATE vehicles SET binding_code')) {
      if (second !== vehicle.id || third !== vehicle.customer_id) return [{ affectedRows: 0 }]
      vehicle.binding_code = first
      return [{ affectedRows: 1 }]
    }
    if (sql.includes('WHERE binding_code = ?')) {
      assert.match(sql, /FOR UPDATE/)
      return [first === vehicle.binding_code && second === vehicle.customer_id && vehicle.status === 'active' ? [vehicle] : []]
    }
    if (sql.includes('WHERE uv.user_id = ? AND v.public_id = ?')) {
      return [first === owner && second === vehicle.public_id && third === vehicle.customer_id ? [vehicle] : []]
    }
    if (sql.includes('DELETE uv FROM user_vehicles')) return [{ affectedRows: 0 }]
    if (sql.includes('FROM customer_feature_settings')) {
      return [[{ feature_key: 'selfLeaseEditing', enabled: Number(selfLeaseEditing) }]]
    }
    if (sql.includes('SELECT user_id, lease_expires_at FROM user_vehicles')) {
      return [owner ? [{ user_id: owner, lease_expires_at: leaseExpiresAt }] : []]
    }
    if (sql.includes('INSERT INTO user_vehicles')) {
      assert.equal(second, vehicle.id)
      if (!owner || params[3]) leaseExpiresAt = third
      owner = first
      return [{ affectedRows: 1 }]
    }
    if (sql.includes('FROM vehicle_status_latest')) {
      assert.equal(first, vehicle.id)
      return [[{ status_json: reportedStatus, updated_at: reportedStatus.updatedAt }]]
    }
    if (sql.includes('FROM user_messages m')) {
      assert.match(sql, /v\.binding_code LIKE/)
      assert.equal(params[2], vehicle.id)
      return [[{
        id: 1, vehicle_id: vehicle.id, public_id: vehicle.public_id,
        event_key: vehicle.id + ':1', vehicle_name: vehicle.name
      }]]
    }
    if (sql.includes('FROM account_transactions t')) {
      return [[{
        id: 1, source_vehicle_id: vehicle.id, source_vehicle_public_id: vehicle.public_id,
        source_vehicle_name: vehicle.name, remark: 'vehicle ' + vehicle.id + ' day 2026-12-02'
      }]]
    }
    if (sql.includes('FROM vehicle_billing_records') || sql.includes('FROM vehicle_deposits')) return [[]]
    throw new Error(`Unexpected query: ${sql}`)
  }
  t.mock.method(pool, 'execute', execute)
  t.mock.method(pool, 'getConnection', async () => ({
    execute, beginTransaction: async () => {}, commit: async () => {}, rollback: async () => {}, release() {}
  }))

  const app = express()
  app.use(express.json())
  app.use('/api/admin', adminRouter)
  app.use('/api/vehicles', vehicleRouter)
  app.use('/api/me', meRouter)
  app.use('/api', businessRouter)
  app.use((error, req, res, next) => res.status(error.statusCode || 500).json({ message: error.message }))
  const server = http.createServer(app)
  const sockets = setupStatusWebSocket(server)
  t.after(() => {
    for (const socket of sockets.clients) socket.terminate()
    sockets.close()
    return new Promise((resolve) => server.close(resolve))
  })
  server.listen(0, '127.0.0.1')
  await once(server, 'listening')
  const origin = 'http://127.0.0.1:' + server.address().port

  async function request(path, account, status, data, method = data ? 'POST' : 'GET') {
    const response = await fetch(origin + path, {
      method, headers: { Authorization: 'Bearer ' + signUserToken(account), 'Content-Type': 'application/json' },
      body: data ? JSON.stringify(data) : undefined
    })
    const json = await response.json()
    assert.equal(response.status, status, JSON.stringify(json))
    if (account.role === 'user') assert.ok(!JSON.stringify(json).includes(vehicle.id))
    return json
  }

  const issuePath = '/api/admin/vehicles/' + vehicle.id + '/binding-code'
  const bindPath = '/api/vehicles/bind'
  await request(issuePath, user, 403, {})
  await request(issuePath, outside, 404, {})
  await request(bindPath, user, 400, { vehicleId: vehicle.id })
  const first = (await request(issuePath, admin, 200, {})).bindingCode
  assert.match(first, /^[0-9a-f]{24}$/)
  await request(bindPath, outsideUser, 404, { bindingCode: first })
  const { vehicle: bound } = await request(bindPath, user, 200, { bindingCode: first.toUpperCase() })
  assert.equal(bound.id, vehicle.public_id)
  assert.equal(bound.bindingCode, first)

  const second = (await request(issuePath, admin, 200, {})).bindingCode
  assert.notEqual(second, first)
  await request(bindPath, user, 404, { bindingCode: first })
  await request(bindPath, otherUser, 409, { bindingCode: second })
  vehicle.status = 'disabled'
  await request(bindPath, user, 404, { bindingCode: second })
  vehicle.status = 'active'
  assert.equal(owner, user.id)
  assert.equal((await request(bindPath, user, 200, { bindingCode: second })).vehicle.id, bound.id)
  leaseExpiresAt = '2026-01-01 23:59:59'
  selfLeaseEditing = false
  const rebound = await request(bindPath, user, 200, { bindingCode: second, leaseExpiresAt: '' })
  assert.equal(rebound.vehicle.leaseExpiresAt, '2026-01-01 23:59:59')
  assert.equal(leaseExpiresAt, '2026-01-01 23:59:59')

  await request('/api/vehicles/' + vehicle.id + '/status', user, 403)
  await request('/api/vehicles/' + bound.id + '/status', otherUser, 403)
  const statusPath = '/api/vehicles/' + bound.id + '/status'
  assert.equal((await request(statusPath, user, 200)).data.vehicleId, bound.id)
  const socket = new WebSocket(origin.replace('http:', 'ws:') + '/ws/vehicles/' + bound.id + '/status?token=' + signUserToken(user))
  await once(socket, 'open')
  const pushed = once(socket, 'message')
  await publishVehicleStatus(vehicle.id, reportedStatus)
  const [payload] = await pushed
  assert.ok(!payload.toString().includes(vehicle.id))
  assert.equal(JSON.parse(payload).vehicleId, bound.id)
  socket.close()
  await once(socket, 'close')

  const { items: [message] } = await request('/api/messages?vehicleId=' + bound.id + '&vehicleQuery=' + second, user, 200)
  assert.equal(message.vehicleId, bound.id)
  const { items: [transaction] } = await request('/api/me/transactions', user, 200)
  assert.equal(transaction.source.vehicleId, bound.id)
  assert.equal(transaction.remark, '')
})
