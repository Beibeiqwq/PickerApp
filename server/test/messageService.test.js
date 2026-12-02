import test from 'node:test'
import assert from 'node:assert/strict'
import {
  createAutomaticBoundUserMessages,
  createAutomaticUserMessage,
  createAutomaticVehicleMessages,
  createAnnouncementMessages,
  createDepositRefundRequestMessages,
  createFaultSupportRequestMessages,
  createVehicleAlertMessages,
  fetchMessagesForUser,
  hasFaultSupportRequest,
  markAllMessagesReadForUser,
  markMessageReadForUser
} from '../src/services/messageService.js'

function captureExecutor(result = []) {
  const calls = []
  return {
    calls,
    execute: async (sql, params) => {
      calls.push({ sql, params })
      return result
    }
  }
}

test('vehicle alerts target the bound user and every active admin', async () => {
  const capture = captureExecutor({ affectedRows: 2 })
  await createVehicleAlertMessages({
    customerId: 'customer-1',
    vehicleId: 'vehicle-1',
    faultId: 21,
    level: 'danger',
    title: '状态异常',
    content: '驱动轮故障'
  }, capture.execute)

  const call = capture.calls[0]
  assert.match(call.sql, /u\.role = 'user'/)
  assert.match(call.sql, /u\.role = 'admin'/)
  assert.match(call.sql, /UNION/)
  assert.deepEqual(call.params, [
    'customer-1',
    'vehicle-1',
    21,
    'danger',
    '状态异常',
    '驱动轮故障',
    'vehicle-1',
    'customer-1',
    'customer-1'
  ])
})

test('announcements are delivered to every active account in the customer', async () => {
  const capture = captureExecutor({ affectedRows: 3 })
  await createAnnouncementMessages({
    customerId: 'customer-1',
    senderUserId: 'admin-1',
    title: '停机维护',
    content: '今晚进行系统维护'
  }, capture.execute)

  const call = capture.calls[0]
  assert.match(call.sql, /message_type/)
  assert.match(call.sql, /u\.status = 'active'/)
  assert.doesNotMatch(call.sql, /u\.role = 'user'/)
  assert.deepEqual(call.params, [
    'customer-1',
    'admin-1',
    '停机维护',
    '今晚进行系统维护',
    'customer-1'
  ])
})

test('support requests are delivered only to active admins and deduplicated', async () => {
  const capture = captureExecutor({ affectedRows: 2 })
  await createFaultSupportRequestMessages({
    customerId: 'customer-1',
    senderUserId: 'user-1',
    vehicleId: 'vehicle-1',
    faultId: 21,
    title: '请求处理故障',
    content: '驱动轮故障'
  }, capture.execute)

  const call = capture.calls[0]
  assert.match(call.sql, /INSERT IGNORE/)
  assert.match(call.sql, /u\.role = 'admin'/)
  assert.match(call.sql, /u\.status = 'active'/)
  assert.deepEqual(call.params, [
    'customer-1',
    'vehicle-1',
    21,
    'user-1',
    '请求处理故障',
    '驱动轮故障',
    'customer-1'
  ])
})

test('deposit refund requests are delivered to active admins with a review target', async () => {
  const capture = captureExecutor({ affectedRows: 2 })
  await createDepositRefundRequestMessages({
    customerId: 'customer-1',
    senderUserId: 'user-1',
    vehicleId: 'vehicle-1',
    requestId: 18,
    title: '押金退还申请',
    content: '用户申请退还押金'
  }, capture.execute)

  const call = capture.calls[0]
  assert.match(call.sql, /deposit_refund_request/)
  assert.match(call.sql, /deposit_refund_requested/)
  assert.match(call.sql, /u\.role = 'admin'/)
  assert.deepEqual(call.params, [
    'customer-1',
    'vehicle-1',
    'user-1',
    '18',
    '押金退还申请',
    '用户申请退还押金',
    'customer-1'
  ])
})

test('support request lookup is scoped by fault and sender', async () => {
  const capture = captureExecutor([{ id: 9 }])
  const exists = await hasFaultSupportRequest(21, 'user-1', capture.execute)

  assert.equal(exists, true)
  assert.deepEqual(capture.calls[0].params, [21, 'user-1'])
})

test('automatic vehicle messages target the bound user and active admins', async () => {
  const capture = captureExecutor({ affectedRows: 2 })
  await createAutomaticVehicleMessages({
    customerId: 'customer-1',
    vehicleId: 'vehicle-1',
    eventType: 'vehicle_offline',
    eventKey: 'vehicle-1:1000',
    level: 'warn',
    title: '小车已下线',
    content: '超过 30 秒未上报'
  }, capture.execute)

  const call = capture.calls[0]
  assert.match(call.sql, /INSERT IGNORE/)
  assert.match(call.sql, /u\.role = 'user'/)
  assert.match(call.sql, /u\.role = 'admin'/)
  assert.match(call.sql, /event_type, event_key/)
  assert.deepEqual(call.params.slice(0, 8), [
    'customer-1',
    'vehicle-1',
    null,
    'vehicle_offline',
    'vehicle-1:1000',
    'warn',
    '小车已下线',
    '超过 30 秒未上报'
  ])
})

test('automatic bound-user messages exclude administrators', async () => {
  const capture = captureExecutor({ affectedRows: 1 })
  await createAutomaticBoundUserMessages({
    customerId: 'customer-1',
    vehicleId: 'vehicle-1',
    faultId: 21,
    eventType: 'fault_resolved',
    eventKey: '21',
    title: '故障已解决',
    content: '设备已恢复'
  }, capture.execute)

  const call = capture.calls[0]
  assert.match(call.sql, /u\.role = 'user'/)
  assert.doesNotMatch(call.sql, /u\.role = 'admin'/)
})

test('automatic user messages are scoped to one active user', async () => {
  const capture = captureExecutor({ affectedRows: 1 })
  await createAutomaticUserMessage({
    customerId: 'customer-1',
    userId: 'user-1',
    vehicleId: 'vehicle-1',
    eventType: 'billing_paid',
    eventKey: 'KF20260715001',
    title: '自动扣费成功',
    content: '已扣费'
  }, capture.execute)

  const call = capture.calls[0]
  assert.match(call.sql, /u\.id = \?/)
  assert.match(call.sql, /u\.status = 'active'/)
  assert.doesNotMatch(call.sql, /UNION/)
})

test('message queries only return the current user recipient rows', async () => {
  const capture = captureExecutor([])
  await fetchMessagesForUser({
    customerId: 'customer-1',
    userId: 'user-1',
    vehicleId: 'vehicle-1'
  }, capture.execute)

  const call = capture.calls[0]
  assert.match(call.sql, /m\.user_id = \?/)
  assert.match(call.sql, /m\.event_type/)
  assert.match(call.sql, /m\.event_key/)
  assert.doesNotMatch(call.sql, /m\.user_id IS NULL/)
  assert.deepEqual(call.params, ['customer-1', 'user-1', 'vehicle-1'])
})

test('message category and vehicle filters apply before paging within the recipient history', async () => {
  const capture = captureExecutor([])
  await fetchMessagesForUser({
    customerId: 'customer-1',
    userId: 'user-1',
    type: 'vehicle_alert',
    vehicleQuery: 'SN%_!',
    before: '51',
    limit: 20
  }, capture.execute)

  const { sql, params } = capture.calls[0]
  assert.match(sql, /anchor\.customer_id = m\.customer_id AND anchor\.user_id = m\.user_id/)
  assert.match(sql, /m\.created_at < anchor\.created_at.*m\.id < anchor\.id/)
  assert.match(sql, /m\.message_type = \?/)
  assert.match(sql, /v\.name LIKE .*v\.sn LIKE .*m\.vehicle_id LIKE/)
  assert.match(sql, /ORDER BY m\.created_at DESC, m\.id DESC\s+LIMIT 21/)
  assert.deepEqual(params, ['51', 'customer-1', 'user-1', 'vehicle_alert', '%SN!%!_!!%', '%SN!%!_!!%', '%SN!%!_!!%'])
})

test('refund results are grouped with refund requests and excluded from automatic reminders', async () => {
  const capture = captureExecutor([])
  const scope = { customerId: 'customer-1', userId: 'user-1' }
  await fetchMessagesForUser({ ...scope, type: 'deposit_refund_request' }, capture.execute)
  await fetchMessagesForUser({ ...scope, type: 'automatic' }, capture.execute)

  assert.match(capture.calls[0].sql, /m\.message_type = 'deposit_refund_request' OR m\.event_type IN \([^)]*'deposit_refund_approved'/)
  assert.match(capture.calls[1].sql, /m\.event_type IS NULL OR m\.event_type NOT IN \([^)]*'deposit_refund_rejected'/)
  assert.deepEqual(capture.calls[1].params, ['customer-1', 'user-1', 'automatic'])
})

test('marking a message read is scoped to the current recipient', async () => {
  const capture = captureExecutor({ affectedRows: 1 })
  await markMessageReadForUser('message-1', {
    customerId: 'customer-1',
    userId: 'user-1'
  }, capture.execute)

  const call = capture.calls[0]
  assert.match(call.sql, /user_id = \?/)
  assert.doesNotMatch(call.sql, /user_id IS NULL/)
  assert.deepEqual(call.params, ['message-1', 'customer-1', 'user-1'])
})

test('marking all messages read updates only unread rows for the current customer and recipient', async () => {
  const capture = captureExecutor({ affectedRows: 28 })
  const result = await markAllMessagesReadForUser({ customerId: 'customer-1', userId: 'user-1' }, capture.execute)

  assert.equal(result.affectedRows, 28)
  assert.equal(capture.calls.length, 1)
  const { sql, params } = capture.calls[0]
  assert.match(sql, /SET read_at = NOW\(\)\s+WHERE customer_id = \? AND user_id = \? AND read_at IS NULL$/)
  assert.deepEqual(params, ['customer-1', 'user-1'])
})
