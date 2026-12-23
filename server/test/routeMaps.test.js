import test from 'node:test'
import assert from 'node:assert/strict'
import express from 'express'
import { createRouteMapReadRouter, createRouteMapUploadRouter } from '../src/routes/routeMaps.js'
import { signUserToken } from '../src/middleware/auth.js'
import { createPasswordHash } from '../src/utils/password.js'
import { pool } from '../src/db.js'

test('route map read requires login and vehicle access', async (t) => {
  const store = { get: async () => ({ map: { map_id: 'demo_map_v1' }, png: Buffer.from('png') }) }
  t.mock.method(pool, 'execute', async (sql) => {
    if (sql.includes('FROM users')) return [[{ id: 'user', customer_id: 'customer', role: 'user', status: 'active' }]]
    if (sql.includes('FROM user_vehicles')) return [[{ id: 'vehicle' }]]
    throw new Error('Unexpected query: ' + sql)
  })
  const app = express()
  app.use('/api/vehicles', createRouteMapReadRouter(store))
  const server = app.listen(0, '127.0.0.1')
  t.after(() => new Promise((resolve) => server.close(resolve)))
  await new Promise((resolve) => server.once('listening', resolve))
  const base = 'http://127.0.0.1:' + server.address().port
  assert.equal((await fetch(base + '/api/vehicles/vehicle/route-maps/demo_map_v1')).status, 401)
  const response = await fetch(base + '/api/vehicles/vehicle/route-maps/demo_map_v1', {
    headers: { Authorization: 'Bearer ' + signUserToken({ id: 'user', customer_id: 'customer', role: 'user' }) }
  })
  assert.equal(response.status, 200)
  assert.equal((await response.json()).map_id, 'demo_map_v1')
})

test('route map upload authenticates the vehicle before validating the map', async (t) => {
  const secret = 'vehicle-secret'
  const hash = createPasswordHash(secret)
  t.mock.method(pool, 'execute', async (sql) => {
    if (sql.includes('FROM vehicle_auth_keys')) return [[{ auth_key_hash: hash, status: 'active' }]]
    throw new Error('Unexpected query: ' + sql)
  })
  const app = express()
  app.use('/api/vehicle-status', createRouteMapUploadRouter({ put: async () => {} }))
  app.use((error, req, res, next) => res.status(error.statusCode || 500).json({ message: error.message }))
  const server = app.listen(0, '127.0.0.1')
  t.after(() => new Promise((resolve) => server.close(resolve)))
  await new Promise((resolve) => server.once('listening', resolve))
  const response = await fetch('http://127.0.0.1:' + server.address().port + '/api/vehicle-status/route-map', {
    method: 'POST',
    headers: { 'content-type': 'application/json' },
    body: JSON.stringify({ vehicleId: 'vehicle', authKey: secret, map: { schema_version: 1 } })
  })
  assert.equal(response.status, 400)
})
