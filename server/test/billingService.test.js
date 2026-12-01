import test, { after } from 'node:test'
import assert from 'node:assert/strict'
import {
  buildBillingOrderNo,
  buildNextBillingInfo,
  buildVehicleOverdueFilter,
  getDueBillingPeriods
} from '../src/services/billingService.js'
import { pool } from '../src/db.js'

after(async () => {
  await pool.end()
})

test('buildBillingOrderNo uses billing date and padded daily sequence', () => {
  const orderNo = buildBillingOrderNo(new Date('2026-07-10T08:30:00'), 7)

  assert.equal(orderNo, 'KF20260710007')
})

test('buildVehicleOverdueFilter scopes vehicle overdue by user and customer', () => {
  const result = buildVehicleOverdueFilter(
    ['vehicle-1', 'vehicle-2'],
    { userId: 'user-1', customerId: 'customer-1' },
    'vehicle_id'
  )

  assert.equal(
    result.whereSql,
    'vehicle_id IN (?,?) AND user_id = ? AND customer_id = ?'
  )
  assert.deepEqual(result.params, ['vehicle-1', 'vehicle-2', 'user-1', 'customer-1'])
})

test('buildVehicleOverdueFilter keeps aliases for joined detail queries', () => {
  const result = buildVehicleOverdueFilter(
    ['vehicle-1'],
    { userId: 'user-1', customerId: 'customer-1' }
  )

  assert.equal(
    result.whereSql,
    'r.vehicle_id IN (?) AND r.user_id = ? AND r.customer_id = ?'
  )
  assert.deepEqual(result.params, ['vehicle-1', 'user-1', 'customer-1'])
})

test('getDueBillingPeriods starts from billing setting update time', () => {
  const periods = getDueBillingPeriods(
    'day',
    new Date('2026-07-01T00:00:00'),
    new Date('2026-07-06T00:00:00'),
    '',
    new Date('2026-07-05T10:00:00')
  )

  assert.equal(periods.length, 1)
  assert.equal(periods[0].dueAt.getTime(), new Date('2026-07-05T10:00:00').getTime())
})

test('getDueBillingPeriods does not backfill before latest billing setting update', () => {
  const periods = getDueBillingPeriods(
    'day',
    new Date('2026-07-01T00:00:00'),
    new Date('2026-07-06T00:00:00'),
    '20260701000000',
    new Date('2026-07-05T10:00:00')
  )

  assert.equal(periods.length, 1)
  assert.equal(periods[0].dueAt.getTime(), new Date('2026-07-05T10:00:00').getTime())
})

test('buildNextBillingInfo uses billing setting update time as first charge time', () => {
  const info = buildNextBillingInfo({
    bindingStartedAt: new Date('2026-07-01T00:00:00'),
    billingUpdatedAt: new Date('2026-07-05T10:00:00'),
    billingMode: 'day',
    billingAmountCents: 100,
    balanceCents: 50
  })

  assert.equal(info.nextBillingAt.getTime(), new Date('2026-07-05T10:00:00').getTime())
  assert.equal(info.nextBillingInsufficient, true)
})

test('getDueBillingPeriods stops at lease expiry date', () => {
  const periods = getDueBillingPeriods(
    'day',
    new Date('2026-07-01T00:00:00'),
    new Date('2026-07-06T00:00:00'),
    '',
    null,
    new Date('2026-07-03T23:59:59')
  )

  assert.equal(periods.length, 3)
  assert.equal(periods.at(-1).dueAt.getTime(), new Date('2026-07-03T00:00:00').getTime())
})

test('buildNextBillingInfo hides next billing after lease expiry', () => {
  const info = buildNextBillingInfo({
    bindingStartedAt: new Date('2026-07-01T00:00:00'),
    billingUpdatedAt: new Date('2026-07-01T00:00:00'),
    billingAmountCents: 100,
    balanceCents: 1000,
    lastPeriodKey: '20260703000000',
    leaseExpiresAt: new Date('2026-07-03T23:59:59')
  })

  assert.equal(info.nextBillingAt, null)
  assert.equal(info.nextBillingAmountCents, 0)
})
