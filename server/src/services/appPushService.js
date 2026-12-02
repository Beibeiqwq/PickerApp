import { config } from '../config.js'
import { pool } from '../db.js'

const MAX_ATTEMPTS = 3
const FIRST_RETRY_SECONDS = 15
const SCAN_LOCK = "SHA2(CONCAT(DATABASE(), ':picker-app-push'), 256)"

export async function runAppPushScan(limit = 20, {
  webhookUrl = config.appPush.webhookUrl,
  authToken = config.appPush.authToken,
  withLock = withScanLock,
  send = sendAppPush
} = {}) {
  if (!webhookUrl) return { disabled: true, processed: 0 }
  const scanLimit = Number.isFinite(limit) ? Math.min(100, Math.max(0, Math.trunc(limit))) : 20

  return withLock(async (execute) => {
    const messages = await execute(
      `SELECT m.id, m.user_id,
              CASE WHEN u.role = 'admin' THEN m.vehicle_id ELSE v.public_id END AS vehicle_id,
              m.message_type, m.fault_id, m.event_type,
              CASE WHEN u.role = 'admin' THEN m.event_key ELSE NULL END AS event_key,
              m.title, m.content, m.app_push_attempts, m.created_at,
              COALESCE(settings.notifications_enabled, 1) AS notifications_enabled,
              u.status AS user_status
       FROM user_messages m
       JOIN users u ON u.id = m.user_id
       LEFT JOIN vehicles v ON v.id = m.vehicle_id AND v.customer_id = m.customer_id
       LEFT JOIN user_settings settings ON settings.user_id = m.user_id
       WHERE m.app_push_status = 'pending'
         AND (m.app_push_next_attempt_at IS NULL OR m.app_push_next_attempt_at <= NOW())
       ORDER BY m.id ASC
       LIMIT ${scanLimit}`
    )
    const result = { processed: messages.length, sent: 0, skipped: 0, retried: 0, failed: 0 }

    for (const message of messages) {
      const outcome = await processMessage(message, execute, (data) => send(webhookUrl, authToken, data))
      result[outcome] += 1
    }
    return result
  })
}

async function processMessage(message, execute, send) {
  if (message.user_status !== 'active' || !Number(message.notifications_enabled)) {
    return skipMessage(execute, message.id, '用户不可用或已关闭通知')
  }
  const devices = await execute(
    `SELECT client_id FROM user_push_devices
     WHERE user_id = ? AND enabled = 1 AND enabled_since <= ?`,
    [message.user_id, message.created_at]
  )
  if (!devices.length) return skipMessage(execute, message.id, '没有已启用的 App 设备')

  try {
    await send({
      cids: devices.map((device) => device.client_id),
      title: message.title,
      content: message.content,
      payload: {
        messageId: String(message.id),
        userId: message.user_id,
        type: message.message_type,
        eventType: message.event_type || '',
        eventKey: message.event_key || '',
        vehicleId: message.vehicle_id || '',
        faultId: message.fault_id ? String(message.fault_id) : ''
      }
    })
  } catch (error) {
    const attempts = Number(message.app_push_attempts) + 1
    const retry = attempts < MAX_ATTEMPTS
    const delay = retry ? FIRST_RETRY_SECONDS * 2 ** (attempts - 1) : null
    const description = Array.from(String(error.message || '推送请求失败')).slice(0, 255).join('')
    await execute(
      `UPDATE user_messages SET app_push_status = ?, app_push_attempts = ?,
             app_push_error_message = ?, app_push_next_attempt_at = TIMESTAMPADD(SECOND, ?, NOW())
       WHERE id = ? AND app_push_status = 'pending'`,
      [retry ? 'pending' : 'failed', attempts, description, delay, message.id]
    )
    return retry ? 'retried' : 'failed'
  }

  await execute(
    `UPDATE user_messages SET app_push_status = 'sent', app_push_attempts = app_push_attempts + 1,
           app_push_error_message = '', app_push_next_attempt_at = NULL, app_push_sent_at = NOW()
     WHERE id = ? AND app_push_status = 'pending'`,
    [message.id]
  )
  return 'sent'
}

async function skipMessage(execute, id, reason) {
  await execute(
    `UPDATE user_messages SET app_push_status = 'skipped',
           app_push_error_message = ?, app_push_next_attempt_at = NULL
     WHERE id = ? AND app_push_status = 'pending'`,
    [reason, id]
  )
  return 'skipped'
}

async function withScanLock(work) {
  const connection = await pool.getConnection()
  let acquired = false
  let released = true
  try {
    const [[row]] = await connection.execute(`SELECT GET_LOCK(${SCAN_LOCK}, 0) AS acquired`)
    acquired = Number(row.acquired) === 1
    if (!acquired) return { busy: true, processed: 0 }
    return await work(async (sql, params = []) => {
      const [rows] = await connection.execute(sql, params)
      return rows
    })
  } finally {
    try {
      if (acquired) {
        released = false
        const [[row]] = await connection.execute(`SELECT RELEASE_LOCK(${SCAN_LOCK}) AS released`)
        released = Number(row.released) === 1
      }
    } finally {
      if (released) connection.release()
      else connection.destroy()
    }
  }
}

async function sendAppPush(webhookUrl, authToken, data) {
  const headers = { 'Content-Type': 'application/json' }
  if (authToken) headers.Authorization = `Bearer ${authToken}`
  const response = await fetch(webhookUrl, {
    method: 'POST',
    headers,
    body: JSON.stringify(data),
    signal: AbortSignal.timeout(8000),
    redirect: 'error'
  })
  if (!response.ok) throw new Error(`推送服务 HTTP ${response.status}`)
  if (response.status === 204) return
  const result = await response.json()
  const errorCode = result?.errCode ?? result?.code
  if (result?.success === false || (errorCode != null && String(errorCode) !== '0')) {
    throw new Error(`推送服务拒绝消息${errorCode == null ? '' : `（${errorCode}）`}`)
  }
  if (String(errorCode) !== '0' && result?.success !== true) {
    throw new Error('推送服务未确认接收消息')
  }
}
