import test, { after } from 'node:test'
import assert from 'node:assert/strict'
import { EventEmitter } from 'node:events'
import { buildBillingStatusPayload, publishVehicleStatus, publishVehicleStatusSnapshot, setupStatusWebSocket } from '../src/ws/statusHub.js'
import { pool } from '../src/db.js'

after(async () => {
  await pool.end()
})

test('buildBillingStatusPayload appends overdue billing fields', () => {
  const payload = buildBillingStatusPayload(
    { vehicleId: 'vehicle-1', connected: true },
    {
      billingStatus: 'overdue',
      billingBlocked: true,
      overdueCents: 1234,
      overdueCount: 2,
      billingReason: '欠费暂停',
      billingMessage: '车辆欠费 ¥12.34，已暂停使用'
    }
  )

  assert.equal(payload.vehicleId, 'vehicle-1')
  assert.equal(payload.connected, true)
  assert.equal(payload.billingStatus, 'overdue')
  assert.equal(payload.billingBlocked, true)
  assert.equal(payload.overdueCents, 1234)
  assert.equal(payload.overdueCount, 2)
  assert.equal(payload.billingReason, '欠费暂停')
  assert.equal(payload.billingMessage, '车辆欠费 ¥12.34，已暂停使用')
})

test('buildBillingStatusPayload appends normal billing fields', () => {
  const payload = buildBillingStatusPayload({ vehicleId: 'vehicle-1' })

  assert.equal(payload.billingStatus, 'normal')
  assert.equal(payload.billingBlocked, false)
  assert.equal(payload.overdueCents, 0)
  assert.equal(payload.overdueCount, 0)
  assert.equal(payload.billingReason, '')
  assert.equal(payload.billingMessage, '')
})

test('a late broadcast cannot overwrite a newer report and a snapshot can refresh its billing', async (t) => {
  const vehicleId = 'vehicle-1'
  const reportedAt = new Date().toISOString()
  const older = {
    vehicleId,
    connected: true,
    updatedAt: new Date(Date.parse(reportedAt) - 1).toISOString(),
    overall: { level: 'OK' }
  }
  const latest = { ...older, updatedAt: reportedAt, overall: { level: 'ERROR' } }
  let finishEarlierQuery
  const earlierQuery = new Promise((resolve) => { finishEarlierQuery = resolve })
  let billingReads = 0
  t.mock.method(pool, 'execute', async (sql) => {
    if (sql.includes('FROM vehicle_status_latest')) {
      const roundedTimestamp = new Date(Math.floor(Date.parse(reportedAt) / 1000) * 1000)
      return [[{ status_json: latest, updated_at: roundedTimestamp, reported_at: reportedAt }]]
    }
    if (sql.includes('SUM(amount_cents)')) {
      billingReads += 1
      if (billingReads === 1) await earlierQuery
      if (billingReads >= 3) return [[{ vehicle_id: vehicleId, overdue_cents: 300, overdue_count: 1 }]]
    }
    return [[]]
  })

  const ws = new EventEmitter()
  ws.OPEN = ws.readyState = 1
  const frames = []
  ws.send = (payload) => frames.push(JSON.parse(payload))
  const wss = setupStatusWebSocket(new EventEmitter())
  t.after(() => {
    ws.emit('close')
    wss.close()
  })
  wss.emit('connection', ws, {}, { vehicleId, vehicleRef: vehicleId, user: { id: 'admin', customer_id: 'customer-1', role: 'admin' } })

  const slowBroadcast = publishVehicleStatus(vehicleId, older)
  await publishVehicleStatus(vehicleId, latest)
  finishEarlierQuery()
  await slowBroadcast
  assert.deepEqual(frames.map((frame) => frame.overall.level), ['ERROR'])

  await publishVehicleStatusSnapshot(vehicleId)
  assert.equal(frames.length, 2)
  assert.equal(frames[1].billingBlocked, true)
  assert.equal(frames[1].overdueCents, 300)
})
