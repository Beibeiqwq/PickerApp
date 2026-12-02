import assert from 'node:assert/strict'
import { once } from 'node:events'
import test from 'node:test'
import express from 'express'
import { pool } from '../src/db.js'
import { signUserToken } from '../src/middleware/auth.js'
import businessRouter from '../src/routes/business.js'
import vehicleRouter from '../src/routes/vehicles.js'

test('普通用户的车辆和鸡房接口不返回车辆全局备注', async (t) => {
  const admin = { id: 'admin', role: 'admin', customer_id: 'customer' }
  const user = { id: 'user', role: 'user', customer_id: 'customer' }
  const vehicle = {
    id: 'vehicle', public_id: 'public-vehicle', binding_code: '1234567890abcdef12345678',
    remark: '全局备注示例', user_remark: '个人备注示例'
  }
  const henhouse = { id: 'house', remark: '鸡房备注示例' }

  t.mock.method(pool, 'execute', async (sql, [firstParam]) => {
    if (sql.includes('FROM users')) return [[firstParam === admin.id ? admin : user]]
    if (sql.includes('FROM henhouses')) return [[henhouse]]
    if (sql.includes('FROM vehicles v')) return [[vehicle]]
    if (sql.includes('FROM vehicle_billing_records') || sql.includes('FROM vehicle_deposits')) return [[]]
    throw new Error(`Unexpected query: ${sql}`)
  })

  const app = express()
  app.use('/api/vehicles', vehicleRouter)
  app.use('/api', businessRouter)
  const server = app.listen(0, '127.0.0.1')
  t.after(() => new Promise((resolve) => server.close(resolve)))
  await once(server, 'listening')

  async function get(path, account) {
    const response = await fetch(`http://127.0.0.1:${server.address().port}${path}`, {
      headers: { Authorization: `Bearer ${signUserToken(account)}` }
    })
    assert.equal(response.status, 200)
    return response.json()
  }

  for (const suffix of ['', '?unassigned=1', '?henhouseId=house']) {
    const { items: [item] } = await get(`/api/vehicles${suffix}`, user)
    assert.equal(item.id, vehicle.public_id)
    assert.equal(item.bindingCode, vehicle.binding_code)
    assert.equal(item.userRemark, vehicle.user_remark)
    assert.equal(Object.hasOwn(item, 'remark'), false)
  }

  const { items: [adminVehicle] } = await get('/api/vehicles', admin)
  assert.equal(adminVehicle.id, vehicle.id)
  assert.equal(adminVehicle.remark, vehicle.remark)

  const { data, vehicles: [henhouseVehicle] } = await get('/api/henhouses/house', user)
  assert.equal(data.remark, henhouse.remark)
  assert.equal(henhouseVehicle.id, vehicle.public_id)
  assert.equal(henhouseVehicle.bindingCode, vehicle.binding_code)
  assert.equal(Object.hasOwn(henhouseVehicle, 'remark'), false)
})
