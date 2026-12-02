import { randomInt } from 'node:crypto'
import { Router } from 'express'
import { authenticate, canAccessVehicle, resolveVehicleAccess } from '../middleware/auth.js'
import { query, withTransaction } from '../db.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { httpError } from '../utils/httpError.js'
import { newId } from '../utils/ids.js'
import { createPasswordHash } from '../utils/password.js'
import { parseStatusJson } from '../utils/statusNormalizer.js'
import { isVehicleOnline } from '../utils/vehicleOnline.js'
import { formatMoney, runBillingForUser } from '../services/billingService.js'
import { publishVehicleStatusSnapshots } from '../ws/statusHub.js'
import { nextOrderNo, ORDER_PREFIX } from '../services/orderService.js'
import {
  MESSAGE_TYPES,
  createAutomaticUserMessage,
  createConnectionExecutor,
  createDepositRefundRequestMessages,
  createFaultSupportRequestMessages,
  fetchMessagesForUser,
  hasFaultSupportRequest,
  markAllMessagesReadForUser,
  markMessageReadForUser
} from '../services/messageService.js'

const router = Router()
const RESET_CODE_TTL_MINUTES = 10

router.post('/password-reset/code', asyncHandler(async (req, res) => {
  const phone = String(req.body?.phone || '').trim()
  if (!phone) return res.status(400).json({ message: '手机号必填' })

  const users = await query(
    `SELECT id, customer_id
     FROM users
     WHERE (username = ? OR phone = ?) AND status = 'active'
     LIMIT 1`,
    [phone, phone]
  )
  const user = users[0]
  if (!user) return res.status(404).json({ message: '账号不存在' })

  const code = String(randomInt(0, 1000000)).padStart(6, '0')
  await query(
    `INSERT INTO password_reset_codes (customer_id, user_id, phone, code, expires_at)
     VALUES (?, ?, ?, ?, DATE_ADD(NOW(), INTERVAL ? MINUTE))`,
    [user.customer_id, user.id, phone, code, RESET_CODE_TTL_MINUTES]
  )

  res.json({
    message: '验证码已生成',
    debugCode: code,
    expiresInMinutes: RESET_CODE_TTL_MINUTES
  })
}))

router.post('/password-reset/confirm', asyncHandler(async (req, res) => {
  const phone = String(req.body?.phone || '').trim()
  const code = String(req.body?.code || '').trim()
  const password = String(req.body?.password || '')
  if (!phone || !code || !password) {
    return res.status(400).json({ message: '手机号、验证码和新密码必填' })
  }

  await withTransaction(async (connection) => {
    const [codes] = await connection.execute(
      `SELECT c.id, c.user_id, c.customer_id
       FROM password_reset_codes c
       JOIN users u ON u.id = c.user_id AND u.status = 'active'
       WHERE c.phone = ?
         AND c.code = ?
         AND c.used_at IS NULL
         AND c.expires_at >= NOW()
       ORDER BY c.created_at DESC
       LIMIT 1
       FOR UPDATE`,
      [phone, code]
    )
    const record = codes[0]
    if (!record) throw httpError(400, '验证码错误或已过期')

    await connection.execute(
      `UPDATE users SET password_hash = ? WHERE id = ? AND customer_id = ?`,
      [createPasswordHash(password), record.user_id, record.customer_id]
    )
    await connection.execute(
      `UPDATE password_reset_codes SET used_at = NOW() WHERE id = ?`,
      [record.id]
    )
  })

  res.json({ success: true })
}))

router.use(authenticate)

router.get('/henhouses', asyncHandler(async (req, res) => {
  const rows = await query(
    `SELECT h.id, h.name, h.location, h.image_url, h.robot_count, h.remark, h.status,
            h.created_at, h.updated_at,
            COUNT(uv.vehicle_id) AS vehicle_count
     FROM henhouses h
     LEFT JOIN vehicles v ON v.henhouse_id = h.id AND v.status != 'disabled'
     LEFT JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = h.user_id
     WHERE h.customer_id = ? AND h.user_id = ? AND h.status != 'disabled'
     GROUP BY h.id
     ORDER BY h.created_at DESC`,
    [req.user.customer_id, req.user.id]
  )
  res.json({
    items: rows.map(toClientHenhouse),
    stats: { total: rows.length }
  })
}))

router.post('/henhouses', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  const name = String(req.body?.name || '').trim()
  const location = String(req.body?.location || '').trim()
  const imageUrl = String(req.body?.imageUrl || '').trim()
  const remark = String(req.body?.remark || '').trim()
  if (!name) return res.status(400).json({ message: '鸡房名称必填' })

  const id = newId()
  await query(
    `INSERT INTO henhouses (id, customer_id, user_id, name, location, image_url, remark)
     VALUES (?, ?, ?, ?, ?, ?, ?)`,
    [id, req.user.customer_id, req.user.id, name, location, imageUrl, remark]
  )
  res.status(201).json({ id })
}))

router.post('/henhouses/:id/vehicles', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  const vehicleRef = String(req.body?.vehicleId || '').trim()
  if (!vehicleRef) return res.status(400).json({ message: '请选择小车' })

  const result = await withTransaction(async (connection) => {
    const [henhouses] = await connection.execute(
      `SELECT id, name
       FROM henhouses
       WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [req.params.id, req.user.customer_id, req.user.id]
    )
    const henhouse = henhouses[0]
    if (!henhouse) throw httpError(404, '鸡房不存在')

    const [vehicles] = await connection.execute(
      `SELECT v.id, v.public_id, v.binding_code, v.henhouse_id, v.name, v.sn
       FROM vehicles v
       JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
       WHERE v.public_id = ?
         AND v.customer_id = ?
         AND v.status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [req.user.id, vehicleRef, req.user.customer_id]
    )
    const vehicle = vehicles[0]
    if (!vehicle) throw httpError(404, '小车不存在或不属于当前用户')
    if (vehicle.henhouse_id) throw httpError(409, '该小车已加入其他鸡房')

    await connection.execute(
      `UPDATE vehicles
       SET henhouse_id = ?
       WHERE id = ? AND customer_id = ? AND henhouse_id IS NULL`,
      [henhouse.id, vehicle.id, req.user.customer_id]
    )

    return {
      id: vehicle.public_id,
      bindingCode: vehicle.binding_code || '',
      name: vehicle.name,
      sn: vehicle.sn,
      henhouseId: henhouse.id,
      henhouseName: henhouse.name
    }
  })

  res.json({ success: true, vehicle: result })
}))

router.delete('/henhouses/:id/vehicles/:vehicleId', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  await withTransaction(async (connection) => {
    const [henhouses] = await connection.execute(
      `SELECT id
       FROM henhouses
       WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [req.params.id, req.user.customer_id, req.user.id]
    )
    if (!henhouses[0]) throw httpError(404, '鸡房不存在')

    const [vehicles] = await connection.execute(
      `SELECT v.id
       FROM vehicles v
       JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
       WHERE v.public_id = ?
         AND v.customer_id = ?
         AND v.henhouse_id = ?
         AND v.status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [req.user.id, req.params.vehicleId, req.user.customer_id, req.params.id]
    )
    const vehicle = vehicles[0]
    if (!vehicle) throw httpError(404, '小车不存在或不在当前鸡房')

    await connection.execute(
      `UPDATE vehicles
       SET henhouse_id = NULL
       WHERE id = ? AND customer_id = ? AND henhouse_id = ?`,
      [vehicle.id, req.user.customer_id, req.params.id]
    )
  })

  res.json({ success: true })
}))

router.get('/henhouses/:id', asyncHandler(async (req, res) => {
  const rows = await query(
    `SELECT id, user_id, name, location, image_url, robot_count, remark, status, created_at, updated_at
     FROM henhouses
     WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'
     LIMIT 1`,
    [req.params.id, req.user.customer_id, req.user.id]
  )
  const item = rows[0]
  if (!item) return res.status(404).json({ message: '鸡房不存在' })

  const vehicleRows = await query(
    `SELECT v.id, v.public_id, v.binding_code, v.henhouse_id, v.name, v.sn, v.status, v.last_online_at,
            s.overall_level, s.updated_at, s.status_json
     FROM vehicles v
     JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
     LEFT JOIN vehicle_status_latest s ON s.vehicle_id = v.id
     WHERE v.customer_id = ?
       AND v.henhouse_id = ?
       AND v.status != 'disabled'
     ORDER BY v.created_at DESC`,
    [req.user.id, req.user.customer_id, req.params.id]
  )
  const isAdmin = req.user.role === 'admin'
  const vehicles = vehicleRows.map((row) => toClientHenhouseVehicle(row, isAdmin))
  const data = toClientHenhouse({ ...item, vehicle_count: vehicles.length })
  res.json({
    data,
    vehicles,
    stats: buildVehicleStats(vehicles)
  })
}))

router.put('/henhouses/:id', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  const name = String(req.body?.name || '').trim()
  const location = String(req.body?.location || '').trim()
  const imageUrl = String(req.body?.imageUrl || '').trim()
  const remark = String(req.body?.remark || '').trim()
  if (!name) return res.status(400).json({ message: '鸡房名称必填' })

  const result = await query(
    `UPDATE henhouses
     SET name = ?, location = ?, image_url = ?, remark = ?
     WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'`,
    [name, location, imageUrl, remark, req.params.id, req.user.customer_id, req.user.id]
  )
  if (result.affectedRows === 0) return res.status(404).json({ message: '鸡房不存在' })
  res.json({ success: true })
}))

router.delete('/henhouses/:id', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  const result = await withTransaction(async (connection) => {
    const [updateResult] = await connection.execute(
      `UPDATE henhouses
       SET status = 'disabled'
       WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'`,
      [req.params.id, req.user.customer_id, req.user.id]
    )
    if (updateResult.affectedRows === 0) return updateResult

    await connection.execute(
      `UPDATE vehicles v
       JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
       SET v.henhouse_id = NULL
       WHERE v.henhouse_id = ? AND v.customer_id = ?`,
      [req.user.id, req.params.id, req.user.customer_id]
    )
    return updateResult
  })
  if (result.affectedRows === 0) return res.status(404).json({ message: '鸡房不存在' })
  res.json({ success: true })
}))

router.get('/messages', asyncHandler(async (req, res) => {
  const vehicleRef = String(req.query.vehicleId || '').trim()
  const vehicleId = vehicleRef ? await resolveVehicleAccess(req.user, vehicleRef) : ''
  if (vehicleRef && !vehicleId) {
    return res.status(403).json({ message: '无权访问该车辆' })
  }

  const type = String(req.query.type || '').trim()
  const vehicleQuery = String(req.query.vehicleQuery || '').trim().slice(0, 120)
  const before = String(req.query.before || '').trim()
  const limit = Math.min(50, Math.max(1, Math.trunc(Number(req.query.limit)) || 50))
  if ((type && !MESSAGE_TYPES.includes(type)) || (before && !/^[1-9]\d{0,19}$/.test(before))) {
    return res.status(400).json({ message: '消息筛选参数不合法' })
  }

  const rows = await fetchMessagesForUser({
    customerId: req.user.customer_id,
    userId: req.user.id,
    vehicleId,
    type,
    vehicleQuery,
    userFacing: req.user.role !== 'admin',
    before,
    limit
  })
  const items = rows.slice(0, limit)
  res.json({
    items: items.map((row) => toClientMessage(row, req.user.role === 'admin')),
    nextCursor: rows.length > limit ? String(items[items.length - 1].id) : ''
  })
}))

router.post('/messages/read-all', asyncHandler(async (req, res) => {
  const result = await markAllMessagesReadForUser({
    customerId: req.user.customer_id,
    userId: req.user.id
  })
  res.json({ success: true, updatedCount: result.affectedRows })
}))

router.post('/messages/:id/read', asyncHandler(async (req, res) => {
  const result = await markMessageReadForUser(req.params.id, {
    customerId: req.user.customer_id,
    userId: req.user.id
  })
  if (result.affectedRows === 0) return res.status(404).json({ message: '消息不存在' })
  res.json({ success: true })
}))

router.get('/settings', asyncHandler(async (req, res) => {
  const settings = await loadUserSettings(req.user)
  res.json({ data: settings })
}))

router.put('/settings', asyncHandler(async (req, res) => {
  const notificationsEnabled = req.body?.notificationsEnabled !== false
  const privacyModeEnabled = req.body?.privacyModeEnabled === true
  const language = ['zh-CN', 'en-US'].includes(req.body?.language) ? req.body.language : 'zh-CN'
  const theme = ['light', 'dark'].includes(req.body?.theme) ? req.body.theme : 'light'

  await query(
    `INSERT INTO user_settings
       (user_id, customer_id, notifications_enabled, privacy_mode_enabled, language, theme)
     VALUES (?, ?, ?, ?, ?, ?)
     ON DUPLICATE KEY UPDATE
       notifications_enabled = VALUES(notifications_enabled),
       privacy_mode_enabled = VALUES(privacy_mode_enabled),
       language = VALUES(language),
       theme = VALUES(theme)`,
    [req.user.id, req.user.customer_id, notificationsEnabled ? 1 : 0, privacyModeEnabled ? 1 : 0, language, theme]
  )

  res.json({ success: true })
}))

router.get('/addresses', asyncHandler(async (req, res) => {
  const rows = await query(
    `SELECT id, contact_name, phone, province, city, district, detail, is_default, created_at, updated_at
     FROM user_addresses
     WHERE user_id = ? AND customer_id = ?
     ORDER BY is_default DESC, created_at DESC`,
    [req.user.id, req.user.customer_id]
  )
  res.json({ items: rows.map(toClientAddress) })
}))

router.post('/addresses', asyncHandler(async (req, res) => {
  const payload = normalizeAddressPayload(req.body)
  if (!payload.contactName || !payload.phone || !payload.detail) {
    return res.status(400).json({ message: '联系人、手机号和详细地址必填' })
  }

  const id = newId()
  await withTransaction(async (connection) => {
    if (payload.isDefault) {
      await connection.execute(
        `UPDATE user_addresses SET is_default = 0 WHERE user_id = ? AND customer_id = ?`,
        [req.user.id, req.user.customer_id]
      )
    }
    await connection.execute(
      `INSERT INTO user_addresses
       (id, customer_id, user_id, contact_name, phone, province, city, district, detail, is_default)
       VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`,
      [
        id,
        req.user.customer_id,
        req.user.id,
        payload.contactName,
        payload.phone,
        payload.province,
        payload.city,
        payload.district,
        payload.detail,
        payload.isDefault ? 1 : 0
      ]
    )
  })
  res.status(201).json({ id })
}))

router.put('/addresses/:id', asyncHandler(async (req, res) => {
  const payload = normalizeAddressPayload(req.body)
  if (!payload.contactName || !payload.phone || !payload.detail) {
    return res.status(400).json({ message: '联系人、手机号和详细地址必填' })
  }

  await withTransaction(async (connection) => {
    if (payload.isDefault) {
      await connection.execute(
        `UPDATE user_addresses SET is_default = 0 WHERE user_id = ? AND customer_id = ?`,
        [req.user.id, req.user.customer_id]
      )
    }
    const [result] = await connection.execute(
      `UPDATE user_addresses
       SET contact_name = ?, phone = ?, province = ?, city = ?, district = ?, detail = ?, is_default = ?
       WHERE id = ? AND user_id = ? AND customer_id = ?`,
      [
        payload.contactName,
        payload.phone,
        payload.province,
        payload.city,
        payload.district,
        payload.detail,
        payload.isDefault ? 1 : 0,
        req.params.id,
        req.user.id,
        req.user.customer_id
      ]
    )
    if (result.affectedRows === 0) throw httpError(404, '地址不存在')
  })
  res.json({ success: true })
}))

router.delete('/addresses/:id', asyncHandler(async (req, res) => {
  const result = await query(
    `DELETE FROM user_addresses WHERE id = ? AND user_id = ? AND customer_id = ?`,
    [req.params.id, req.user.id, req.user.customer_id]
  )
  if (result.affectedRows === 0) return res.status(404).json({ message: '地址不存在' })
  res.json({ success: true })
}))

router.get('/deposits', asyncHandler(async (req, res) => {
  const vehicleRef = String(req.query.vehicleId || '').trim()
  const vehicleId = vehicleRef ? await resolveVehicleAccess(req.user, vehicleRef) : ''
  if (vehicleRef && !vehicleId) {
    return res.status(403).json({ message: '无权访问该车辆' })
  }

  const params = []
  const refundJoinSql = req.user.role === 'user'
    ? `LEFT JOIN deposit_refund_requests rr
      ON rr.vehicle_id = v.id
        AND rr.customer_id = v.customer_id
        AND rr.user_id = ?
        AND rr.status = 'pending'`
    : `LEFT JOIN deposit_refund_requests rr ON 1 = 0`
  if (req.user.role === 'user') params.push(req.user.id)
  params.push(req.user.customer_id)
  let filterSql = ''
  if (vehicleId) {
    filterSql = ' AND v.id = ?'
    params.push(vehicleId)
  }
  if (req.user.role !== 'admin') {
    filterSql += ' AND EXISTS (SELECT 1 FROM user_vehicles uv WHERE uv.vehicle_id = v.id AND uv.user_id = ?)'
    params.push(req.user.id)
  }

  const rows = await query(
    `SELECT v.id AS vehicle_id, v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn,
            d.amount_cents, d.paid_cents, d.status, d.paid_at, d.refunded_at, d.remark, d.updated_at,
            rr.id AS refund_request_id, rr.status AS refund_request_status,
            rr.amount_cents AS refund_request_amount_cents, rr.requested_at AS refund_requested_at
     FROM vehicles v
     LEFT JOIN vehicle_deposits d ON d.vehicle_id = v.id
     ${refundJoinSql}
     WHERE v.customer_id = ? AND v.status != 'disabled'${filterSql}
     ORDER BY v.created_at DESC`,
    params
  )
  res.json({ items: rows.map((row) => toClientDeposit(row, req.user.role === 'admin')) })
}))

router.post('/deposits/:vehicleId/pay', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员无需缴纳押金' })
  }

  const result = await withTransaction(async (connection) => {
    const [vehicles] = await connection.execute(
      `SELECT v.id AS vehicle_id, v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn
       FROM vehicles v
       JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
       WHERE v.public_id = ? AND v.customer_id = ? AND v.status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [req.user.id, req.params.vehicleId, req.user.customer_id]
    )
    const vehicle = vehicles[0]
    if (!vehicle) throw httpError(404, '押金车辆不存在或无权访问')

    const [deposits] = await connection.execute(
      `SELECT amount_cents, paid_cents, status, paid_at, refunded_at, remark, updated_at
       FROM vehicle_deposits
       WHERE vehicle_id = ? AND customer_id = ?
       LIMIT 1
       FOR UPDATE`,
      [vehicle.vehicle_id, req.user.customer_id]
    )
    const deposit = { ...vehicle, ...(deposits[0] || {}) }

    const amountCents = Number(deposit.amount_cents || 0)
    const paidCents = deposit.status === 'paid' ? Number(deposit.paid_cents || 0) : 0
    const pendingCents = Math.max(0, amountCents - paidCents)
    if (amountCents <= 0) throw httpError(400, '该车辆无需缴纳押金')
    if (deposit.status === 'paid' && pendingCents <= 0) {
      return {
        vehicleId: vehicle.vehicle_id,
        balanceCents: null,
        deposit: toClientDeposit({
          ...deposit,
          paid_cents: amountCents,
          status: 'paid'
        })
      }
    }

    const [users] = await connection.execute(
      `SELECT balance_cents
       FROM users
       WHERE id = ? AND customer_id = ? AND status = 'active'
       LIMIT 1
       FOR UPDATE`,
      [req.user.id, req.user.customer_id]
    )
    const user = users[0]
    if (!user) throw httpError(401, '登录已失效')

    const balanceCents = Number(user.balance_cents || 0)
    if (balanceCents < pendingCents) throw httpError(400, '余额不足，请先充值')

    const nextBalance = balanceCents - pendingCents
    const orderNo = await nextOrderNo(connection, ORDER_PREFIX.deposit)
    await connection.execute(
      `UPDATE users SET balance_cents = ? WHERE id = ? AND customer_id = ?`,
      [nextBalance, req.user.id, req.user.customer_id]
    )
    await connection.execute(
      `UPDATE vehicle_deposits
       SET paid_cents = amount_cents,
           status = 'paid',
           paid_at = NOW(),
           updated_at = NOW()
       WHERE vehicle_id = ? AND customer_id = ?`,
      [deposit.vehicle_id, req.user.customer_id]
    )
    await connection.execute(
      `INSERT INTO account_transactions
       (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
       VALUES (?, ?, ?, 'deduct', ?, ?, ?, ?)`,
      [
        req.user.customer_id,
        req.user.id,
        orderNo,
        `小车押金：${deposit.vehicle_name || deposit.vehicle_sn || '小车'}`,
        -pendingCents,
        nextBalance,
        `deposit ${deposit.vehicle_id}`
      ]
    )

    return {
      vehicleId: vehicle.vehicle_id,
      balanceCents: nextBalance,
      orderNo,
      deposit: toClientDeposit({
        ...deposit,
        paid_cents: amountCents,
        status: 'paid',
        paid_at: new Date()
      })
    }
  })
  const { vehicleId, ...data } = result
  const { vehicleIds, ...billingResult } = await runBillingForUser(req.user.id, req.user.customer_id)
  await publishVehicleStatusSnapshots([vehicleId, ...vehicleIds])

  res.json({ success: true, data: { ...data, billingResult } })
}))

router.post('/deposits/:vehicleId/refund-request', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不能发起押金退还申请' })
  }

  const result = await withTransaction(async (connection) => {
    const [vehicles] = await connection.execute(
      `SELECT v.id AS vehicle_id, v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn
       FROM vehicles v
       JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
       WHERE v.public_id = ? AND v.customer_id = ? AND v.status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [req.user.id, req.params.vehicleId, req.user.customer_id]
    )
    const vehicle = vehicles[0]
    if (!vehicle) throw httpError(404, '押金车辆不存在或无权访问')

    const [deposits] = await connection.execute(
      `SELECT amount_cents, paid_cents, status
       FROM vehicle_deposits
       WHERE vehicle_id = ? AND customer_id = ?
       LIMIT 1
       FOR UPDATE`,
      [vehicle.vehicle_id, req.user.customer_id]
    )
    const deposit = deposits[0]
    const refundAmountCents = Number(deposit?.paid_cents || 0)
    if (!deposit || deposit.status !== 'paid' || refundAmountCents <= 0) {
      throw httpError(400, '当前押金不可申请退还')
    }

    const [pendingRequests] = await connection.execute(
      `SELECT id
       FROM deposit_refund_requests
       WHERE customer_id = ? AND vehicle_id = ? AND status = 'pending'
       LIMIT 1`,
      [req.user.customer_id, vehicle.vehicle_id]
    )
    if (pendingRequests.length > 0) throw httpError(409, '押金退还申请正在审核中')

    const [insertResult] = await connection.execute(
      `INSERT INTO deposit_refund_requests
       (customer_id, vehicle_id, user_id, amount_cents)
       VALUES (?, ?, ?, ?)`,
      [req.user.customer_id, vehicle.vehicle_id, req.user.id, refundAmountCents]
    )
    const requestId = insertResult.insertId
    const execute = createConnectionExecutor(connection)
    const senderName = req.user.display_name || req.user.username || '用户'
    const adminDelivery = await createDepositRefundRequestMessages({
      customerId: req.user.customer_id,
      senderUserId: req.user.id,
      vehicleId: vehicle.vehicle_id,
      requestId,
      title: '押金退还申请',
      content: `${senderName}申请退还${vehicle.vehicle_name || vehicle.vehicle_id}押金 ¥${formatMoney(refundAmountCents)}，请审核`
    }, execute)
    if (Number(adminDelivery.affectedRows || 0) === 0) {
      throw httpError(503, '当前暂无可审核的管理员')
    }

    await createAutomaticUserMessage({
      customerId: req.user.customer_id,
      userId: req.user.id,
      vehicleId: vehicle.vehicle_id,
      eventType: 'deposit_refund_requested',
      eventKey: String(requestId),
      title: '已发起押金退还请求',
      content: '等待管理员审核'
    }, execute)

    return {
      id: requestId,
      vehicleId: vehicle.public_id,
      amountCents: refundAmountCents,
      status: 'pending'
    }
  })

  res.status(201).json({ success: true, data: result })
}))

router.get('/faults', asyncHandler(async (req, res) => {
  const vehicleRef = String(req.query.vehicleId || '').trim()
  const vehicleId = vehicleRef ? await resolveVehicleAccess(req.user, vehicleRef) : ''
  if (vehicleRef && !vehicleId) {
    return res.status(403).json({ message: '无权访问该车辆' })
  }

  const params = [req.user.customer_id]
  let filterSql = ''
  if (vehicleId) {
    filterSql = ' AND f.vehicle_id = ?'
    params.push(vehicleId)
  }
  if (req.user.role !== 'admin') {
    filterSql += ' AND EXISTS (SELECT 1 FROM user_vehicles uv WHERE uv.vehicle_id = f.vehicle_id AND uv.user_id = ?)'
    params.push(req.user.id)
  }

  const rows = await query(
    `SELECT f.id, f.vehicle_id, f.level, f.title, f.description, f.status,
            f.resolved_at, f.created_at, f.updated_at,
            v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn
     FROM vehicle_faults f
     JOIN vehicles v ON v.id = f.vehicle_id
     WHERE f.customer_id = ?${filterSql}
     ORDER BY f.created_at DESC
     LIMIT 50`,
    params
  )
  res.json({ items: rows.map((row) => toClientFault(row, req.user.role === 'admin')) })
}))

router.get('/faults/:id', asyncHandler(async (req, res) => {
  const rows = await query(
    `SELECT f.id, f.vehicle_id, f.level, f.title, f.description, f.status,
            f.resolved_at, f.created_at, f.updated_at,
            v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn
     FROM vehicle_faults f
     JOIN vehicles v ON v.id = f.vehicle_id
     WHERE f.id = ? AND f.customer_id = ?
     LIMIT 1`,
    [req.params.id, req.user.customer_id]
  )
  const item = rows[0]
  if (!item) return res.status(404).json({ message: '故障记录不存在' })
  if (!(await canAccessVehicle(req.user, item.vehicle_id))) {
    return res.status(403).json({ message: '无权访问该车辆' })
  }
  const supportRequested = req.user.role === 'user'
    ? await hasFaultSupportRequest(item.id, req.user.id)
    : false
  res.json({ data: { ...toClientFault(item, req.user.role === 'admin'), supportRequested } })
}))

router.post('/faults/:id/support-request', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(403).json({ message: '仅普通用户可以提交故障求助' })
  }

  const rows = await query(
    `SELECT f.id, f.vehicle_id, f.title, f.description, f.status,
            v.name AS vehicle_name, v.sn AS vehicle_sn
     FROM vehicle_faults f
     JOIN vehicles v ON v.id = f.vehicle_id
     WHERE f.id = ? AND f.customer_id = ?
     LIMIT 1`,
    [req.params.id, req.user.customer_id]
  )
  const fault = rows[0]
  if (!fault) return res.status(404).json({ message: '故障记录不存在' })
  if (!(await canAccessVehicle(req.user, fault.vehicle_id))) {
    return res.status(403).json({ message: '无权处理该车辆故障' })
  }
  if (fault.status === 'resolved') {
    return res.status(400).json({ message: '故障已解决，无需联系客服' })
  }
  if (await hasFaultSupportRequest(fault.id, req.user.id)) {
    return res.json({ success: true, alreadyRequested: true, recipientCount: 0 })
  }

  const adminRows = await query(
    `SELECT COUNT(*) AS count
     FROM users
     WHERE customer_id = ? AND role = 'admin' AND status = 'active'`,
    [req.user.customer_id]
  )
  if (Number(adminRows[0]?.count || 0) === 0) {
    return res.status(503).json({ message: '当前暂无可联系的管理员' })
  }

  const senderName = req.user.display_name || req.user.username || '用户'
  const supportTitle = `${senderName}请求处理故障`.slice(0, 120)
  const supportContent = `${fault.vehicle_name || fault.vehicle_sn}：${fault.title}${fault.description ? `，${fault.description}` : ''}`.slice(0, 500)
  const result = await createFaultSupportRequestMessages({
    customerId: req.user.customer_id,
    senderUserId: req.user.id,
    vehicleId: fault.vehicle_id,
    faultId: fault.id,
    title: supportTitle,
    content: supportContent
  })

  res.status(201).json({
    success: true,
    alreadyRequested: Number(result.affectedRows || 0) === 0,
    recipientCount: Number(result.affectedRows || 0)
  })
}))

async function loadUserSettings(user) {
  const rows = await query(
    `SELECT notifications_enabled, privacy_mode_enabled, language, theme, updated_at
     FROM user_settings
     WHERE user_id = ? AND customer_id = ?
     LIMIT 1`,
    [user.id, user.customer_id]
  )
  const row = rows[0]
  if (!row) {
    return {
      notificationsEnabled: true,
      privacyModeEnabled: false,
      language: 'zh-CN',
      theme: 'light',
      updatedAt: ''
    }
  }
  return {
    notificationsEnabled: Boolean(row.notifications_enabled),
    privacyModeEnabled: Boolean(row.privacy_mode_enabled),
    language: row.language,
    theme: row.theme,
    updatedAt: row.updated_at
  }
}

function normalizeAddressPayload(data = {}) {
  return {
    contactName: String(data.contactName || '').trim(),
    phone: String(data.phone || '').trim(),
    province: String(data.province || '').trim(),
    city: String(data.city || '').trim(),
    district: String(data.district || '').trim(),
    detail: String(data.detail || '').trim(),
    isDefault: data.isDefault === true
  }
}

function toClientHenhouse(row) {
  return {
    id: row.id,
    name: row.name,
    location: row.location || '',
    imageUrl: row.image_url || '',
    robotCount: Number(row.vehicle_count ?? row.robot_count ?? 0),
    remark: row.remark || '',
    status: row.status,
    createdAt: row.created_at,
    updatedAt: row.updated_at
  }
}

function toClientHenhouseVehicle(row, isAdmin) {
  const online = isVehicleOnline(row.updated_at)
  const status = online ? parseStatusJson(row.status_json, { updatedAt: row.updated_at }) : null
  return {
    id: isAdmin ? row.id : row.public_id,
    bindingCode: row.binding_code || '',
    henhouseId: row.henhouse_id || '',
    name: row.name,
    sn: row.sn,
    status: row.status,
    online,
    overallLevel: online ? (status?.overall?.level || row.overall_level || 'UNKNOWN') : 'UNKNOWN',
    batteryPercent: status?.battery?.percent ?? null,
    workProgress: normalizeWorkProgress(status?.workProgress),
    lastOnlineAt: row.last_online_at,
    updatedAt: row.updated_at
  }
}

function normalizeWorkProgress(value) {
  const percent = Number(value?.percent || 0)
  return {
    percent: Math.max(0, Math.min(100, Number.isNaN(percent) ? 0 : percent)),
    stage: value?.stage || '-',
    text: value?.text || '暂无工作进度',
    updatedAt: value?.updatedAt || ''
  }
}

function buildVehicleStats(items) {
  const batteryValues = items
    .map((item) => item.batteryPercent)
    .filter((value) => typeof value === 'number' && !Number.isNaN(value))
  return {
    total: items.length,
    online: items.filter((item) => item.online).length,
    offline: items.filter((item) => !item.online).length,
    warning: items.filter((item) => item.overallLevel === 'WARN').length,
    error: items.filter((item) => item.overallLevel === 'ERROR').length,
    averageBatteryPercent: batteryValues.length
      ? Math.round((batteryValues.reduce((sum, value) => sum + value, 0) / batteryValues.length) * 10) / 10
      : null
  }
}

function toClientMessage(row, isAdmin) {
  return {
    id: row.id,
    type: row.message_type || 'vehicle_alert',
    eventType: row.event_type || '',
    eventKey: isAdmin ? (row.event_key || '') : '',
    faultId: row.fault_id || '',
    senderUserId: row.sender_user_id || '',
    senderName: row.sender_display_name || row.sender_username || '',
    vehicleId: (isAdmin ? row.vehicle_id : row.public_id) || '',
    vehicleName: row.vehicle_name || '',
    vehicleSn: row.vehicle_sn || '',
    level: row.level,
    title: row.title,
    content: row.content || '',
    read: Boolean(row.read_at),
    readAt: row.read_at,
    createdAt: row.created_at
  }
}

function toClientAddress(row) {
  return {
    id: row.id,
    contactName: row.contact_name,
    phone: row.phone,
    province: row.province || '',
    city: row.city || '',
    district: row.district || '',
    detail: row.detail || '',
    isDefault: Boolean(row.is_default),
    createdAt: row.created_at,
    updatedAt: row.updated_at
  }
}

function toClientDeposit(row, isAdmin = false) {
  const amountCents = Number(row.amount_cents || 0)
  const rawPaidCents = Number(row.paid_cents || 0)
  const rawStatus = row.status || 'unpaid'
  const paidCents = rawStatus === 'paid' ? rawPaidCents : 0
  const pendingCents = ['refunded', 'waived'].includes(rawStatus)
    ? 0
    : Math.max(0, amountCents - paidCents)
  let status = 'unpaid'
  if (amountCents <= 0) status = 'waived'
  else if (rawStatus === 'refunded') status = 'refunded'
  else if (rawStatus === 'paid' && pendingCents <= 0) status = 'paid'
  return {
    vehicleId: isAdmin ? row.vehicle_id : row.public_id,
    vehicleName: row.vehicle_name || row.vehicle_sn || '小车',
    vehicleSn: row.vehicle_sn || '',
    amountCents,
    paidCents,
    pendingCents,
    status,
    paidAt: row.paid_at,
    refundedAt: row.refunded_at,
    refundRequest: row.refund_request_id
      ? {
          id: row.refund_request_id,
          status: row.refund_request_status,
          amountCents: Number(row.refund_request_amount_cents || 0),
          requestedAt: row.refund_requested_at
        }
      : null,
    remark: row.remark || '',
    updatedAt: row.updated_at
  }
}

function toClientFault(row, isAdmin) {
  return {
    id: row.id,
    vehicleId: isAdmin ? row.vehicle_id : row.public_id,
    vehicleName: row.vehicle_name || row.vehicle_sn || '小车',
    vehicleSn: row.vehicle_sn || '',
    level: row.level,
    title: row.title,
    description: row.description || '',
    status: row.status,
    resolvedAt: row.resolved_at,
    createdAt: row.created_at,
    updatedAt: row.updated_at
  }
}

export default router
