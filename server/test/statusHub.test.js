import test, { after } from 'node:test'
import assert from 'node:assert/strict'
import { buildBillingStatusPayload } from '../src/ws/statusHub.js'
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
