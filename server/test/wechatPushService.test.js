import test, { after } from 'node:test'
import assert from 'node:assert/strict'
import { pool } from '../src/db.js'
import { config } from '../src/config.js'
import {
  buildWechatTemplatePayload,
  listWechatTemplates,
  resolveWechatTemplateKey
} from '../src/services/wechatPushService.js'

after(async () => {
  await pool.end()
})

const baseMessage = {
  id: 1,
  user_id: 'user-1',
  vehicle_id: 'vehicle-1',
  vehicle_name: '一号捡蛋小车',
  vehicle_sn: 'CAR-001',
  henhouse_name: '第一鸡房',
  wechat_openid: 'openid-1',
  created_at: new Date(2026, 6, 16, 10, 30),
  title: '测试消息',
  content: '测试内容'
}

test('configured template ids match the selected WeChat templates', () => {
  assert.deepEqual(
    listWechatTemplates().map((item) => item.id),
    [
      'O1nkrdgZJPEZdwp5SpJ1STz9cuP294wVqlaWcIcuqtg',
      '-4KlsOsJK0AEK3wk8-Kbae7wwXQN1xk2f4dV-od9COI',
      'ZQuD9nDH7SMk5pP-NvNX3koHvldYlPpLnPUFeBFiy1g',
      'WzvCCN-_NvJcDK8Z7ASsVuIgVMYg2G-8x-OLX4Q02Yo',
      'W7GgJfAkvBh5WvEApVarEct50a2w7WU7UMucB3aOekI'
    ]
  )
})

test('template selection gives specialized events priority over generic unread messages', () => {
  assert.equal(resolveWechatTemplateKey({ event_type: 'fault_resolved' }), 'repairProgress')
  assert.equal(resolveWechatTemplateKey({ message_type: 'vehicle_alert' }), 'deviceAlert')
  assert.equal(resolveWechatTemplateKey({ event_type: 'billing_paid' }), 'deduction')
  assert.equal(resolveWechatTemplateKey({ event_type: 'task_completed' }), 'runtime')
  assert.equal(resolveWechatTemplateKey({ message_type: 'announcement' }), 'unread')
  assert.equal(resolveWechatTemplateKey({ event_type: 'vehicle_online' }), '')
})

test('repair progress payload uses the fault id, handler and resolved state', () => {
  const payload = buildWechatTemplatePayload({
    ...baseMessage,
    event_type: 'fault_resolved',
    fault_id: 37,
    handler_display_name: '张三'
  }, 'repairProgress')

  assert.equal(payload.data.character_string1.value, 'FAULT-37')
  assert.equal(payload.data.phrase2.value, '已完成')
  assert.equal(payload.data.name3.value, '张三')
  assert.equal(payload.data.phrase7.value, '已解决')
})

test('device alert payload enforces field lengths and error codes', () => {
  const payload = buildWechatTemplatePayload({
    ...baseMessage,
    message_type: 'automatic',
    event_type: 'battery_critical',
    content: '电量严重不足，请立即安排工作人员为设备充电并检查电池状态'
  }, 'deviceAlert')

  assert.equal(payload.data.character_string14.value, 'BATTERY_CRITICAL')
  assert.equal(Array.from(payload.data.thing9.value).length, 20)
  assert.equal(payload.page, 'pages/messages/index?vehicleId=vehicle-1')
})

test('deduction payload uses the transaction amount, remark and order number', () => {
  const payload = buildWechatTemplatePayload({
    ...baseMessage,
    event_type: 'overdue_settled',
    event_key: 'KF20260716001',
    transaction_amount_cents: -12345,
    transaction_remark: 'vehicle vehicle-1 day 20260716'
  }, 'deduction')

  assert.equal(payload.data.thing1.value, '欠费补扣')
  assert.equal(payload.data.amount2.value, '¥123.45')
  assert.equal(payload.data.character_string5.value, 'KF20260716001')
})

test('runtime and unread payloads use task and source-specific fields', () => {
  const runtime = buildWechatTemplatePayload({
    ...baseMessage,
    event_type: 'task_failed',
    title: 'follow_path',
    content: '路径执行失败'
  }, 'runtime')
  assert.equal(runtime.data.phrase3.value, '异常')
  assert.equal(runtime.data.thing7.value, 'follow_path')
  assert.equal(runtime.data.thing2.value, '第一鸡房')

  const unread = buildWechatTemplatePayload({
    ...baseMessage,
    event_type: 'lease_expired',
    title: '租期今日到期'
  }, 'unread')
  assert.equal(unread.data.thing19.value, '租赁服务')
})
