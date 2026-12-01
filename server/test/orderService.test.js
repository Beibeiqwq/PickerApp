import test from 'node:test'
import assert from 'node:assert/strict'
import {
  buildOrderNo,
  nextOrderNo,
  ORDER_PREFIX,
  transactionOrderPrefix
} from '../src/services/orderService.js'

test('buildOrderNo combines type prefix, date and daily sequence', () => {
  assert.equal(
    buildOrderNo(ORDER_PREFIX.recharge, new Date('2026-07-15T09:30:00'), 1),
    'CZ20260715001'
  )
  assert.equal(
    buildOrderNo(ORDER_PREFIX.deposit, new Date('2026-07-15T10:30:00'), 1000),
    'YJ202607151000'
  )
})

test('nextOrderNo uses the atomic daily sequence returned by database', async () => {
  const sqlCalls = []
  const connection = {
    async execute(sql, params = []) {
      sqlCalls.push({ sql, params })
      if (sql.includes('SELECT LAST_INSERT_ID()')) return [[{ sequence: 12 }]]
      return [{}]
    }
  }

  const orderNo = await nextOrderNo(
    connection,
    ORDER_PREFIX.billing,
    new Date('2026-07-15T11:30:00')
  )

  assert.equal(orderNo, 'KF20260715012')
  assert.equal(sqlCalls[0].params[0], '2026-07-15')
})

test('transactionOrderPrefix covers every account transaction type', () => {
  assert.equal(transactionOrderPrefix({ type: 'recharge' }), ORDER_PREFIX.recharge)
  assert.equal(transactionOrderPrefix({ type: 'deduct', remark: 'deposit vehicle-1' }), ORDER_PREFIX.deposit)
  assert.equal(transactionOrderPrefix({ type: 'adjust' }), ORDER_PREFIX.adjustment)
  assert.equal(transactionOrderPrefix({ type: 'deduct' }), ORDER_PREFIX.billing)
})
