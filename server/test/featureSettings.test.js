import assert from 'node:assert/strict'
import { once } from 'node:events'
import test from 'node:test'
import express from 'express'
import { pool } from '../src/db.js'
import { signUserToken } from '../src/middleware/auth.js'
import adminRouter from '../src/routes/admin.js'
import authRouter from '../src/routes/auth.js'
import meRouter from '../src/routes/me.js'
import vehicleRouter from '../src/routes/vehicles.js'

test('后台开关按客户生效，关闭后用户操作被拦截', async (t) => {
  const admin = { id: 'admin', customer_id: 'default', role: 'admin' }
  const otherAdmin = { id: 'other-admin', customer_id: 'other', role: 'admin' }
  const user = { id: 'user', customer_id: 'default', role: 'user', phone: '13800000001' }
  const otherUser = { id: 'other-user', customer_id: 'other', role: 'user' }
  const vehicleId = 'vehicle'
  const vehicleRef = 'public-vehicle'
  const users = [admin, otherAdmin, user, otherUser]
  const settings = { default: new Map(), other: new Map() }
  let lease = '2026-01-01 23:59:59'

  async function execute(sql, params = []) {
    const [first, second, third, fourth] = params
    if (sql.includes('FROM users')) return [users.filter((account) => account.id === first)]
    if (sql.includes('FROM customers')) return [[{ id: admin.customer_id }]]
    if (sql.includes('SELECT enabled FROM customer_feature_settings')) {
      const enabled = settings[first].get(second)
      return [enabled === undefined ? [] : [{ enabled }]]
    }
    if (sql.includes('SELECT feature_key, enabled FROM customer_feature_settings')) {
      return [[...settings[first]].map(([feature_key, enabled]) => ({ feature_key, enabled }))]
    }
    if (sql.includes('INSERT INTO customer_feature_settings')) {
      settings[first].set(second, third)
      return [{ affectedRows: 1 }]
    }
    if (sql.includes('UPDATE users SET display_name')) {
      assert.equal(third, user.id)
      Object.assign(user, { display_name: first, email: second })
      return [{ affectedRows: 1 }]
    }
    if (sql.includes('WHERE uv.user_id = ? AND v.public_id = ?')) {
      return [first === user.id && second === vehicleRef && third === user.customer_id ? [{ id: vehicleId }] : []]
    }
    if (sql.includes('UPDATE user_vehicles uv')) {
      const inScope = second === user.id && third === vehicleId && fourth === user.customer_id
      if (inScope) lease = first
      return [{ affectedRows: Number(inScope) }]
    }
    if (sql.includes('JOIN vehicle_billing_settings b')) return [[]]
    throw new Error('Unexpected query: ' + sql)
  }
  t.mock.method(pool, 'execute', execute)
  t.mock.method(pool, 'getConnection', async () => ({
    execute, beginTransaction: async () => {}, commit: async () => {}, rollback: async () => {}, release() {}
  }))

  const app = express()
  app.use(express.json())
  app.use('/api/admin', adminRouter)
  app.use('/api/auth', authRouter)
  app.use('/api/me', meRouter)
  app.use('/api/vehicles', vehicleRouter)
  app.use((error, req, res, next) => res.status(error.statusCode || 500).json({ message: error.message }))
  const server = app.listen(0, '127.0.0.1')
  t.after(() => new Promise((resolve) => server.close(resolve)))
  await once(server, 'listening')
  const origin = 'http://127.0.0.1:' + server.address().port

  async function request(method, path, account, expectedStatus, body) {
    const headers = { 'Content-Type': 'application/json' }
    if (account) headers.Authorization = 'Bearer ' + signUserToken(account)
    const response = await fetch(origin + path, { method, headers, body: JSON.stringify(body) })
    const result = await response.json()
    assert.equal(response.status, expectedStatus, JSON.stringify(result))
    if (method === 'GET' && expectedStatus === 200) assert.equal(response.headers.get('cache-control'), 'no-store')
    return result.data ?? result
  }

  const adminPath = '/api/admin/features'
  const registrationPath = '/api/auth/registration-status'
  const leasePath = '/api/vehicles/' + vehicleRef + '/lease'
  const adminLeasePath = '/api/admin/users/' + user.id + '/vehicles/' + vehicleId + '/lease'
  const initial = await request('GET', adminPath, admin, 200)
  assert.equal(initial.canManagePublicRegistration, true)
  assert.equal(initial.features.simulatedRecharge, false)
  assert.equal(initial.features.selfPhoneChange, false)
  assert.equal(initial.features.selfPasswordReset, false)
  await request('GET', adminPath, null, 401)
  await request('GET', adminPath, user, 403)
  await request('PUT', adminPath + '/simulatedRecharge', user, 403, { enabled: true })
  await request('PUT', adminPath + '/simulatedRecharge', admin, 400, { enabled: 'true' })
  await request('PUT', adminPath + '/selfPasswordReset', admin, 400, { enabled: true })
  await request('PUT', adminPath + '/selfPhoneChange', admin, 400, { enabled: true })

  await request('PUT', adminPath + '/simulatedRecharge', admin, 200, { enabled: true })
  assert.equal((await request('GET', '/api/me/features', user, 200)).simulatedRecharge, true)
  assert.equal((await request('GET', '/api/me/features', otherUser, 200)).simulatedRecharge, false)
  await request('PUT', adminPath + '/simulatedRecharge', admin, 200, { enabled: false })
  await request('POST', '/api/me/recharge', user, 403, { amountCents: 100, paymentMethod: 'wechat' })

  assert.equal((await request('GET', registrationPath, null, 200)).enabled, true)
  await request('PUT', adminPath + '/publicRegistration', otherAdmin, 403, { enabled: false })
  await request('PUT', adminPath + '/publicRegistration', admin, 200, { enabled: false })
  assert.equal((await request('GET', registrationPath, null, 200)).enabled, false)
  const other = await request('GET', adminPath, otherAdmin, 200)
  assert.equal(other.canManagePublicRegistration, false)
  assert.equal(other.features.publicRegistration, false)
  await request('POST', '/api/auth/register', null, 403, { phone: '13800000003', displayName: '测试', password: 'test-password' })

  await request('PUT', adminPath + '/selfVehicleBinding', admin, 200, { enabled: false })
  await request('POST', '/api/vehicles/bind', user, 403, { bindingCode: '0'.repeat(24) })
  assert.equal((await request('GET', '/api/me/features', otherUser, 200)).selfVehicleBinding, true)

  await request('PUT', adminPath + '/selfLeaseEditing', admin, 200, { enabled: false })
  await request('PUT', leasePath, user, 403, { leaseExpiresAt: null })
  await request('PUT', adminLeasePath, otherAdmin, 404, { leaseExpiresAt: null })
  assert.equal(lease, '2026-01-01 23:59:59')
  await request('PUT', adminLeasePath, admin, 200, { leaseExpiresAt: null })
  assert.equal(lease, null)

  await request('POST', '/api/me/phone-code', user, 403, { phone: '13800000004' })
  await request('PUT', '/api/me/profile', user, 403, { phone: '13800000004', displayName: '测试' })
  const profile = await request('PUT', '/api/me/profile', user, 200, { displayName: '新昵称', email: 'test@example.invalid' })
  assert.equal(profile.phone, '13800000001')
  assert.equal(profile.displayName, '新昵称')
  assert.equal(profile.email, 'test@example.invalid')
})
