import { config } from '../config.js'
import { query } from '../db.js'
import { sendSubscribeMessage } from './wechatClient.js'

const TEMPLATE_KEYS = {
  repairProgress: 'repairProgress',
  deviceAlert: 'deviceAlert',
  deduction: 'deduction',
  runtime: 'runtime',
  unread: 'unread'
}

const REPAIR_EVENTS = new Set(['fault_processing', 'fault_resolved'])
const DEVICE_EVENTS = new Set(['vehicle_offline', 'battery_low', 'battery_critical'])
const DEDUCTION_EVENTS = new Set(['billing_paid', 'overdue_settled'])
const RUNTIME_EVENTS = new Set(['task_started', 'task_completed', 'task_failed'])
const UNREAD_EVENTS = new Set([
  'deposit_refund_requested',
  'deposit_refund_approved',
  'deposit_refund_rejected',
  'balance_insufficient',
  'lease_renewal_reminder',
  'lease_expired'
])
const UNREAD_MESSAGE_TYPES = new Set(['announcement', 'support_request', 'deposit_refund_request'])
const TRANSIENT_ERROR_CODES = new Set([-1, 43108, 45011])
const MAX_ATTEMPTS = 3

export function listWechatTemplates() {
  return Object.entries(config.wechat.templates).map(([key, template]) => ({
    key,
    id: template.id,
    title: template.title
  }))
}

export function resolveWechatTemplateKey(message) {
  if (REPAIR_EVENTS.has(message.event_type)) return TEMPLATE_KEYS.repairProgress
  if (message.message_type === 'vehicle_alert' || DEVICE_EVENTS.has(message.event_type)) {
    return TEMPLATE_KEYS.deviceAlert
  }
  if (DEDUCTION_EVENTS.has(message.event_type)) return TEMPLATE_KEYS.deduction
  if (RUNTIME_EVENTS.has(message.event_type)) return TEMPLATE_KEYS.runtime
  if (UNREAD_MESSAGE_TYPES.has(message.message_type) || UNREAD_EVENTS.has(message.event_type)) {
    return TEMPLATE_KEYS.unread
  }
  return ''
}

export function buildWechatTemplatePayload(message, templateKey) {
  const template = config.wechat.templates[templateKey]
  if (!template?.id) return null

  const builders = {
    [TEMPLATE_KEYS.repairProgress]: buildRepairProgressData,
    [TEMPLATE_KEYS.deviceAlert]: buildDeviceAlertData,
    [TEMPLATE_KEYS.deduction]: buildDeductionData,
    [TEMPLATE_KEYS.runtime]: buildRuntimeData,
    [TEMPLATE_KEYS.unread]: buildUnreadData
  }
  const buildData = builders[templateKey]
  if (!buildData) return null

  const vehicleQuery = message.vehicle_id
    ? `?vehicleId=${encodeURIComponent(message.vehicle_id)}`
    : ''
  return {
    touser: message.wechat_openid,
    template_id: template.id,
    page: `pages/messages/index${vehicleQuery}`,
    miniprogram_state: config.wechat.miniProgramState,
    lang: 'zh_CN',
    data: buildData(message)
  }
}

export async function runWechatPushScan(limit = 20) {
  if (!config.wechat.appId || !config.wechat.appSecret) {
    return { disabled: true, processed: 0 }
  }

  const scanLimit = normalizeScanLimit(limit)

  const messages = await query(
    `SELECT m.id, m.user_id,
            CASE WHEN u.role = 'admin' THEN m.vehicle_id ELSE v.public_id END AS vehicle_id,
            m.message_type, m.fault_id,
            m.event_type, m.event_key, m.title, m.content, m.created_at,
            m.wechat_push_attempts,
            u.wechat_openid,
            COALESCE(settings.notifications_enabled, 1) AS notifications_enabled,
            v.name AS vehicle_name, v.sn AS vehicle_sn,
            h.name AS henhouse_name,
            handler.display_name AS handler_display_name,
            tx.title AS transaction_title,
            tx.amount_cents AS transaction_amount_cents,
            CASE WHEN u.role = 'admin' THEN tx.remark ELSE tx.title END AS transaction_remark
     FROM user_messages m
     JOIN users u ON u.id = m.user_id AND u.status = 'active'
     LEFT JOIN user_settings settings ON settings.user_id = m.user_id
     LEFT JOIN vehicles v ON v.id = m.vehicle_id AND v.customer_id = m.customer_id
     LEFT JOIN henhouses h ON h.id = v.henhouse_id
     LEFT JOIN vehicle_faults fault ON fault.id = m.fault_id
     LEFT JOIN users handler ON handler.id = fault.handler_user_id
     LEFT JOIN account_transactions tx ON tx.order_no = m.event_key
     WHERE m.wechat_push_status = 'pending'
       AND (m.wechat_push_next_attempt_at IS NULL OR m.wechat_push_next_attempt_at <= NOW())
     ORDER BY m.id ASC
     LIMIT ${scanLimit}`
  )

  let sent = 0
  let skipped = 0
  let retried = 0
  let failed = 0
  for (const message of messages) {
    const result = await processWechatMessage(message)
    if (result === 'sent') sent += 1
    if (result === 'skipped') skipped += 1
    if (result === 'retry') retried += 1
    if (result === 'failed') failed += 1
  }
  return { processed: messages.length, sent, skipped, retried, failed }
}

async function processWechatMessage(message) {
  const templateKey = resolveWechatTemplateKey(message)
  if (!templateKey) return markSkipped(message.id, 'NOT_MAPPED', '该消息不需要微信推送')

  const templateId = config.wechat.templates[templateKey]?.id
  if (!message.wechat_openid) return markSkipped(message.id, 'OPENID_MISSING', '用户未绑定微信')
  if (!Number(message.notifications_enabled)) {
    return markSkipped(message.id, 'NOTIFICATIONS_DISABLED', '用户已关闭微信消息通知')
  }

  const subscriptions = await query(
    `SELECT remaining_count
     FROM user_wechat_subscriptions
     WHERE user_id = ? AND template_id = ?
     LIMIT 1`,
    [message.user_id, templateId]
  )
  if (Number(subscriptions[0]?.remaining_count || 0) <= 0) {
    return markSkipped(message.id, 'NOT_SUBSCRIBED', '没有可用的订阅次数', templateId)
  }

  const payload = buildWechatTemplatePayload(message, templateKey)
  try {
    const result = await sendSubscribeMessage(payload)
    const errorCode = Number(result.errcode || 0)
    if (errorCode === 0) {
      await query(
        `UPDATE user_wechat_subscriptions
         SET remaining_count = GREATEST(remaining_count - 1, 0), status = 'accept'
         WHERE user_id = ? AND template_id = ?`,
        [message.user_id, templateId]
      )
      await query(
        `UPDATE user_messages
         SET wechat_push_status = 'sent', wechat_template_id = ?,
             wechat_push_attempts = wechat_push_attempts + 1,
             wechat_push_error_code = NULL, wechat_push_error_message = '',
             wechat_push_next_attempt_at = NULL, wechat_push_sent_at = NOW()
         WHERE id = ? AND wechat_push_status = 'pending'`,
        [templateId, message.id]
      )
      return 'sent'
    }

    if (errorCode === 43101) {
      await query(
        `UPDATE user_wechat_subscriptions
         SET remaining_count = 0
         WHERE user_id = ? AND template_id = ?`,
        [message.user_id, templateId]
      )
      return markSkipped(message.id, String(errorCode), result.errmsg || '用户未订阅消息', templateId)
    }

    if (TRANSIENT_ERROR_CODES.has(errorCode)) {
      return scheduleRetry(message, String(errorCode), result.errmsg || '微信接口暂时不可用', templateId)
    }
    return markFailed(message.id, String(errorCode), result.errmsg || '微信消息发送失败', templateId)
  } catch (error) {
    return scheduleRetry(message, String(error.code || 'NETWORK_ERROR'), error.message, templateId)
  }
}

async function scheduleRetry(message, errorCode, errorMessage, templateId) {
  const attempts = Number(message.wechat_push_attempts || 0) + 1
  if (attempts >= MAX_ATTEMPTS) {
    return markFailed(message.id, errorCode, errorMessage, templateId, attempts)
  }
  const nextAttemptAt = new Date(Date.now() + attempts * 30 * 1000)
  await query(
    `UPDATE user_messages
     SET wechat_template_id = ?, wechat_push_attempts = ?,
         wechat_push_error_code = ?, wechat_push_error_message = ?,
         wechat_push_next_attempt_at = ?
     WHERE id = ? AND wechat_push_status = 'pending'`,
    [templateId, attempts, cleanErrorCode(errorCode), truncate(errorMessage, 255), nextAttemptAt, message.id]
  )
  return 'retry'
}

async function markSkipped(messageId, errorCode, errorMessage, templateId = null) {
  await query(
    `UPDATE user_messages
     SET wechat_push_status = 'skipped', wechat_template_id = ?,
         wechat_push_error_code = ?, wechat_push_error_message = ?,
         wechat_push_next_attempt_at = NULL
     WHERE id = ? AND wechat_push_status = 'pending'`,
    [templateId, cleanErrorCode(errorCode), truncate(errorMessage, 255), messageId]
  )
  return 'skipped'
}

async function markFailed(messageId, errorCode, errorMessage, templateId, attempts = null) {
  const attemptsSql = attempts === null ? 'wechat_push_attempts + 1' : '?'
  const params = attempts === null
    ? [templateId, cleanErrorCode(errorCode), truncate(errorMessage, 255), messageId]
    : [attempts, templateId, cleanErrorCode(errorCode), truncate(errorMessage, 255), messageId]
  await query(
    `UPDATE user_messages
     SET wechat_push_status = 'failed', wechat_push_attempts = ${attemptsSql},
         wechat_template_id = ?, wechat_push_error_code = ?,
         wechat_push_error_message = ?, wechat_push_next_attempt_at = NULL
     WHERE id = ? AND wechat_push_status = 'pending'`,
    params
  )
  return 'failed'
}

function buildRepairProgressData(message) {
  const resolved = message.event_type === 'fault_resolved'
  return {
    character_string1: dataValue(truncate(`FAULT-${message.fault_id || message.event_key || ''}`, 32)),
    phrase2: dataValue(resolved ? '已完成' : '处理中'),
    name3: dataValue(normalizeName(message.handler_display_name, resolved ? '系统' : '管理员')),
    phrase7: dataValue(resolved ? '已解决' : '维修中')
  }
}

function buildDeviceAlertData(message) {
  const codeMap = {
    vehicle_offline: 'OFFLINE',
    battery_low: 'BATTERY_LOW',
    battery_critical: 'BATTERY_CRITICAL'
  }
  const errorCode = message.message_type === 'vehicle_alert'
    ? `FAULT-${message.fault_id || ''}`
    : codeMap[message.event_type] || 'DEVICE_ALERT'
  return {
    character_string1: dataValue(truncate(message.vehicle_sn || message.vehicle_id || 'UNKNOWN', 32)),
    date3: dataValue(formatDateTime(message.created_at)),
    thing8: dataValue(truncate(message.vehicle_name || '捡蛋小车', 20)),
    thing9: dataValue(truncate(message.content || message.title, 20)),
    character_string14: dataValue(truncate(errorCode, 32))
  }
}

function buildDeductionData(message) {
  const overdue = message.event_type === 'overdue_settled'
  const cents = Math.abs(Number(message.transaction_amount_cents || 0))
  return {
    thing1: dataValue(overdue ? '欠费补扣' : '自动扣费'),
    amount2: dataValue(`¥${(cents / 100).toFixed(2)}`),
    thing3: dataValue(truncate(message.transaction_remark || message.transaction_title || message.content, 20)),
    character_string5: dataValue(truncate(message.event_key || '', 32))
  }
}

function buildRuntimeData(message) {
  const statusMap = {
    task_started: '执行中',
    task_completed: '已完成',
    task_failed: '异常'
  }
  return {
    thing6: dataValue(truncate(message.vehicle_name || '捡蛋小车', 20)),
    thing2: dataValue(truncate(message.henhouse_name || '未分配鸡房', 20)),
    phrase3: dataValue(statusMap[message.event_type] || '未知'),
    thing7: dataValue(truncate(message.title || '采摘任务', 20)),
    thing9: dataValue(truncate(message.content || '状态已更新', 20))
  }
}

function buildUnreadData(message) {
  return {
    time2: dataValue(formatDateTime(message.created_at)),
    thing3: dataValue(truncate(message.content || message.title, 20)),
    thing4: dataValue(truncate(message.title || '新消息', 20)),
    thing19: dataValue(unreadSource(message))
  }
}

function unreadSource(message) {
  if (message.message_type === 'announcement') return '系统公告'
  if (message.message_type === 'support_request') return '故障服务'
  if (message.message_type === 'deposit_refund_request' || String(message.event_type).startsWith('deposit_refund_')) {
    return '押金服务'
  }
  if (message.event_type === 'balance_insufficient') return '账户服务'
  if (String(message.event_type).startsWith('lease_')) return '租赁服务'
  return '系统消息'
}

function dataValue(value) {
  return { value: String(value || '-') }
}

function normalizeName(value, fallback) {
  const text = String(value || '').trim()
  if (/^[\u4e00-\u9fff]{1,10}$/.test(text)) return text
  if (/^[A-Za-z ._-]{1,20}$/.test(text)) return text
  return fallback
}

function formatDateTime(value) {
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return '-'
  const pad = (number) => String(number).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}

function truncate(value, maxLength) {
  return Array.from(String(value || '')).slice(0, maxLength).join('')
}

function cleanErrorCode(value) {
  return truncate(value, 40)
}

function normalizeScanLimit(value) {
  const parsed = Number(value)
  if (!Number.isFinite(parsed)) return 20
  return Math.min(Math.max(Math.trunc(parsed), 0), 100)
}
