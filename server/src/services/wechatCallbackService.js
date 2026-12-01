import { createHash } from 'node:crypto'
import { query } from '../db.js'

const CALLBACK_EVENTS = new Set([
  'subscribe_msg_popup_event',
  'subscribe_msg_change_event',
  'subscribe_msg_sent_event'
])

export async function processWechatCallbackEvent(payload, execute = query) {
  const eventType = String(payload?.Event || payload?.event || '').trim()
  if (!CALLBACK_EVENTS.has(eventType)) return { handled: false, items: 0 }

  const openid = String(payload.FromUserName || payload.fromUserName || '').trim()
  const createTime = String(payload.CreateTime || payload.createTime || '')
  const items = callbackItems(payload, eventType)
  const users = openid
    ? await execute(`SELECT id FROM users WHERE wechat_openid = ? LIMIT 1`, [openid])
    : []
  const userId = users[0]?.id || null
  let handledItems = 0

  for (let index = 0; index < items.length; index += 1) {
    const item = items[index] || {}
    const templateId = String(item.TemplateId || item.templateId || '').trim()
    const subscriptionStatus = String(
      item.SubscribeStatusString || item.subscribeStatusString || ''
    ).trim()
    const messageId = String(item.MsgID || item.MsgId || item.msgId || '').trim()
    const errorCode = String(item.ErrorCode ?? item.errorCode ?? '').trim()
    const errorStatus = String(item.ErrorStatus || item.errorStatus || '').trim()
    const eventKey = createHash('sha256')
      .update([
        eventType,
        openid,
        createTime,
        templateId,
        messageId,
        subscriptionStatus,
        errorCode,
        String(index)
      ].join('|'))
      .digest('hex')

    const result = await execute(
      `INSERT IGNORE INTO wechat_callback_events
         (event_key, user_id, openid, event_type, template_id,
          subscription_status, message_id, error_code, error_status, payload_json)
       VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`,
      [
        eventKey,
        userId,
        openid,
        eventType,
        templateId || null,
        subscriptionStatus || null,
        messageId || null,
        errorCode || null,
        errorStatus || null,
        JSON.stringify(payload)
      ]
    )
    if (Number(result.affectedRows || 0) === 0) continue

    handledItems += 1
    if (userId && templateId) {
      await syncSubscription(execute, {
        userId,
        templateId,
        eventType,
        subscriptionStatus
      })
    }
  }
  return { handled: true, items: handledItems }
}

export function callbackItems(payload, eventType) {
  const nestedKeys = {
    subscribe_msg_popup_event: 'SubscribeMsgPopupEvent',
    subscribe_msg_change_event: 'SubscribeMsgChangeEvent',
    subscribe_msg_sent_event: 'SubscribeMsgSentEvent'
  }
  const nested = payload?.[nestedKeys[eventType]]
  const value = payload?.List ?? nested?.List ?? []
  if (Array.isArray(value)) return value
  return value && typeof value === 'object' ? [value] : []
}

async function syncSubscription(execute, data) {
  const { userId, templateId, eventType, subscriptionStatus } = data
  if (eventType === 'subscribe_msg_sent_event') return

  if (eventType === 'subscribe_msg_change_event') {
    await execute(
      `INSERT INTO user_wechat_subscriptions
         (user_id, template_id, status, remaining_count)
       VALUES (?, ?, 'reject', 0)
       ON DUPLICATE KEY UPDATE status = 'reject', remaining_count = 0`,
      [userId, templateId]
    )
    return
  }

  const status = ['accept', 'reject', 'ban', 'filter'].includes(subscriptionStatus)
    ? subscriptionStatus
    : 'reject'
  await execute(
    `INSERT INTO user_wechat_subscriptions
       (user_id, template_id, status, remaining_count)
     VALUES (?, ?, ?, ?)
     ON DUPLICATE KEY UPDATE
       status = VALUES(status),
       remaining_count = CASE
         WHEN VALUES(status) = 'accept' THEN GREATEST(remaining_count, 1)
         WHEN VALUES(status) = 'ban' THEN 0
         ELSE remaining_count
       END`,
    [userId, templateId, status, status === 'accept' ? 1 : 0]
  )
}
