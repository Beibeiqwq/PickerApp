import { query } from '../db.js'

export const MESSAGE_TYPES = ['vehicle_alert', 'support_request', 'announcement', 'deposit_refund_request', 'automatic']
const REFUND_EVENT_SQL = "('deposit_refund_requested', 'deposit_refund_approved', 'deposit_refund_rejected')"

export function createConnectionExecutor(connection) {
  return async (sql, params = []) => {
    const [result] = await connection.execute(sql, params)
    return result
  }
}

export async function createVehicleAlertMessages(message, execute = query) {
  const { customerId, vehicleId, faultId, level, title, content } = message
  return execute(
    `INSERT INTO user_messages
       (customer_id, user_id, vehicle_id, message_type, fault_id, level, title, content, wechat_push_status)
     SELECT ?, recipients.user_id, ?, 'vehicle_alert', ?, ?, ?, ?, 'pending'
     FROM (
       SELECT uv.user_id
       FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.vehicle_id = ?
         AND u.customer_id = ?
         AND u.role = 'user'
         AND u.status = 'active'
       UNION
       SELECT u.id AS user_id
       FROM users u
       WHERE u.customer_id = ?
         AND u.role = 'admin'
         AND u.status = 'active'
     ) recipients`,
    [customerId, vehicleId, faultId, level, title, content, vehicleId, customerId, customerId]
  )
}

export async function createAnnouncementMessages(announcement, execute = query) {
  const { customerId, senderUserId, title, content } = announcement
  return execute(
    `INSERT INTO user_messages
       (customer_id, user_id, message_type, sender_user_id, level, title, content, wechat_push_status)
     SELECT ?, u.id, 'announcement', ?, 'info', ?, ?, 'pending'
     FROM users u
     WHERE u.customer_id = ? AND u.status = 'active'`,
    [customerId, senderUserId, title, content, customerId]
  )
}

export async function createFaultSupportRequestMessages(request, execute = query) {
  const { customerId, senderUserId, vehicleId, faultId, title, content } = request
  return execute(
    `INSERT IGNORE INTO user_messages
       (customer_id, user_id, vehicle_id, message_type, fault_id, sender_user_id, level, title, content, wechat_push_status)
     SELECT ?, u.id, ?, 'support_request', ?, ?, 'warn', ?, ?, 'pending'
     FROM users u
     WHERE u.customer_id = ? AND u.role = 'admin' AND u.status = 'active'`,
    [customerId, vehicleId, faultId, senderUserId, title, content, customerId]
  )
}

export async function createDepositRefundRequestMessages(request, execute = query) {
  const { customerId, senderUserId, vehicleId, requestId, title, content } = request
  return execute(
    `INSERT IGNORE INTO user_messages
       (customer_id, user_id, vehicle_id, message_type, sender_user_id,
        event_type, event_key, level, title, content, wechat_push_status)
     SELECT ?, u.id, ?, 'deposit_refund_request', ?,
            'deposit_refund_requested', ?, 'warn', ?, ?, 'pending'
     FROM users u
     WHERE u.customer_id = ? AND u.role = 'admin' AND u.status = 'active'`,
    [customerId, vehicleId, senderUserId, String(requestId), title, content, customerId]
  )
}

export async function createAutomaticVehicleMessages(message, execute = query) {
  const {
    customerId,
    vehicleId,
    faultId = null,
    eventType,
    eventKey,
    level = 'info',
    title,
    content
  } = message
  return execute(
    `INSERT IGNORE INTO user_messages
       (customer_id, user_id, vehicle_id, message_type, fault_id,
        event_type, event_key, level, title, content, wechat_push_status)
     SELECT ?, recipients.user_id, ?, 'automatic', ?, ?, ?, ?, ?, ?, 'pending'
     FROM (
       SELECT uv.user_id
       FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.vehicle_id = ?
         AND u.customer_id = ?
         AND u.role = 'user'
         AND u.status = 'active'
       UNION
       SELECT u.id AS user_id
       FROM users u
       WHERE u.customer_id = ?
         AND u.role = 'admin'
         AND u.status = 'active'
     ) recipients`,
    [
      customerId,
      vehicleId,
      faultId,
      eventType,
      eventKey,
      level,
      title,
      content,
      vehicleId,
      customerId,
      customerId
    ]
  )
}

export async function createAutomaticBoundUserMessages(message, execute = query) {
  const {
    customerId,
    vehicleId,
    faultId = null,
    eventType,
    eventKey,
    level = 'info',
    title,
    content
  } = message
  return execute(
    `INSERT IGNORE INTO user_messages
       (customer_id, user_id, vehicle_id, message_type, fault_id,
        event_type, event_key, level, title, content, wechat_push_status)
     SELECT ?, uv.user_id, ?, 'automatic', ?, ?, ?, ?, ?, ?, 'pending'
     FROM user_vehicles uv
     JOIN users u ON u.id = uv.user_id
     WHERE uv.vehicle_id = ?
       AND u.customer_id = ?
       AND u.role = 'user'
       AND u.status = 'active'`,
    [
      customerId,
      vehicleId,
      faultId,
      eventType,
      eventKey,
      level,
      title,
      content,
      vehicleId,
      customerId
    ]
  )
}

export async function createAutomaticUserMessage(message, execute = query) {
  const {
    customerId,
    userId,
    vehicleId = null,
    faultId = null,
    eventType,
    eventKey,
    level = 'info',
    title,
    content
  } = message
  return execute(
    `INSERT IGNORE INTO user_messages
       (customer_id, user_id, vehicle_id, message_type, fault_id,
        event_type, event_key, level, title, content, wechat_push_status)
     SELECT ?, u.id, ?, 'automatic', ?, ?, ?, ?, ?, ?, 'pending'
     FROM users u
     WHERE u.id = ?
       AND u.customer_id = ?
       AND u.role = 'user'
       AND u.status = 'active'`,
    [
      customerId,
      vehicleId,
      faultId,
      eventType,
      eventKey,
      level,
      title,
      content,
      userId,
      customerId
    ]
  )
}

export async function hasFaultSupportRequest(faultId, senderUserId, execute = query) {
  const rows = await execute(
    `SELECT id
     FROM user_messages
     WHERE message_type = 'support_request'
       AND fault_id = ?
       AND sender_user_id = ?
     LIMIT 1`,
    [faultId, senderUserId]
  )
  return rows.length > 0
}

export async function fetchMessagesForUser(filters, execute = query) {
  const { customerId, userId, vehicleId, type, vehicleQuery, userFacing, before, limit = 50 } = filters
  const params = before ? [before, customerId, userId] : [customerId, userId]
  const conditions = ['m.customer_id = ?', 'm.user_id = ?']

  if (vehicleId) {
    conditions.push('m.vehicle_id = ?')
    params.push(vehicleId)
  }
  if (type === 'deposit_refund_request') {
    conditions.push(`(m.message_type = 'deposit_refund_request' OR m.event_type IN ${REFUND_EVENT_SQL})`)
  } else if (type) {
    conditions.push('m.message_type = ?')
    params.push(type)
    if (type === 'automatic') {
      conditions.push(`(m.event_type IS NULL OR m.event_type NOT IN ${REFUND_EVENT_SQL})`)
    }
  }
  if (vehicleQuery) {
    const pattern = '%' + vehicleQuery.replace(/[!%_]/g, '!$&') + '%'
    const vehicleIdentifierMatch = userFacing
      ? `(v.binding_code LIKE ? ESCAPE '!' AND EXISTS (
           SELECT 1 FROM user_vehicles uv WHERE uv.vehicle_id = v.id AND uv.user_id = m.user_id
         ))`
      : "m.vehicle_id LIKE ? ESCAPE '!'"
    conditions.push(`(v.name LIKE ? ESCAPE '!' OR v.sn LIKE ? ESCAPE '!' OR ${vehicleIdentifierMatch})`)
    params.push(pattern, pattern, pattern)
  }

  const cursorJoin = before ? `JOIN user_messages anchor ON anchor.id = ?
       AND anchor.customer_id = m.customer_id AND anchor.user_id = m.user_id` : ''
  if (before) {
    conditions.push('(m.created_at < anchor.created_at OR (m.created_at = anchor.created_at AND m.id < anchor.id))')
  }
  const pageSize = Math.min(50, Math.max(1, Math.trunc(Number(limit)) || 50))

  return execute(
    `SELECT m.id, m.vehicle_id, m.message_type, m.fault_id, m.sender_user_id, m.event_type, m.event_key,
            m.level, m.title, m.content, m.read_at, m.created_at,
            v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn,
            sender.display_name AS sender_display_name, sender.username AS sender_username
     FROM user_messages m
     ${cursorJoin}
     LEFT JOIN vehicles v ON v.id = m.vehicle_id AND v.customer_id = m.customer_id
     LEFT JOIN users sender ON sender.id = m.sender_user_id AND sender.customer_id = m.customer_id
     WHERE ${conditions.join('\n       AND ')}
     ORDER BY m.created_at DESC, m.id DESC
     LIMIT ${pageSize + 1}`,
    params
  )
}

export async function markMessageReadForUser(messageId, user, execute = query) {
  return execute(
    `UPDATE user_messages
     SET read_at = NOW()
     WHERE id = ? AND customer_id = ? AND user_id = ?`,
    [messageId, user.customerId, user.userId]
  )
}

export async function markAllMessagesReadForUser(user, execute = query) {
  return execute(
    `UPDATE user_messages
     SET read_at = NOW()
     WHERE customer_id = ? AND user_id = ? AND read_at IS NULL`,
    [user.customerId, user.userId]
  )
}
