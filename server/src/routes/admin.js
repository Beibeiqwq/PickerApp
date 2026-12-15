import { Router } from 'express'
import { authenticate, requireAdmin } from '../middleware/auth.js'
import { query, withTransaction } from '../db.js'
import { newId, newVehicleBindingCode, newVehiclePublicId } from '../utils/ids.js'
import { createPasswordHash } from '../utils/password.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { httpError } from '../utils/httpError.js'
import {
  isFeatureEnabled, loadCustomerFeatures, loadDefaultCustomerId, updateCustomerFeature
} from '../services/featureService.js'
import { updateAssignedVehicleLease } from '../services/leaseService.js'
import { parseStatusJson } from '../utils/statusNormalizer.js'
import { isVehicleOnline } from '../utils/vehicleOnline.js'
import {
  buildNextBillingInfo,
  buildBillingSource,
  formatMoney,
  reconcileUserBilling,
  runBillingForUser,
  summarizeBillingChanges
} from '../services/billingService.js'
import { createAnnouncementMessages } from '../services/messageService.js'
import adminBillingRouter from './adminBilling.js'
import { adminDepositRouter } from './deposits.js'
import { adminFaultRouter } from './faults.js'
import {
  invalidateUserStatusSubscriptions,
  invalidateVehicleStatusSubscriptions,
  publishVehicleStatusSnapshots
} from '../ws/statusHub.js'

const router = Router()

router.use(authenticate, requireAdmin)
router.use(adminBillingRouter, adminDepositRouter, adminFaultRouter)

router.get('/features', asyncHandler(async (req, res) => {
  const customerId = req.user.customer_id
  const [features, defaultCustomerId] = await Promise.all([
    loadCustomerFeatures(customerId),
    loadDefaultCustomerId()
  ])
  const canManagePublicRegistration = customerId === defaultCustomerId
  if (!canManagePublicRegistration) {
    features.publicRegistration = await isFeatureEnabled(defaultCustomerId, 'publicRegistration')
  }
  res.set('Cache-Control', 'no-store').json({ data: { features, canManagePublicRegistration } })
}))

router.put('/features/:key', asyncHandler(async (req, res) => {
  const { enabled } = req.body || {}
  await updateCustomerFeature(req.user.customer_id, req.params.key, enabled)
  res.json({ data: { enabled } })
}))

router.post('/announcements', asyncHandler(async (req, res) => {
  const title = String(req.body?.title || '').trim()
  const content = String(req.body?.content || '').trim()
  if (!title || !content) {
    return res.status(400).json({ message: '公告标题和内容必填' })
  }
  if (title.length > 120) {
    return res.status(400).json({ message: '公告标题不能超过 120 个字符' })
  }
  if (content.length > 500) {
    return res.status(400).json({ message: '公告内容不能超过 500 个字符' })
  }

  const result = await createAnnouncementMessages({
    customerId: req.user.customer_id,
    senderUserId: req.user.id,
    title,
    content
  })
  res.status(201).json({
    success: true,
    recipientCount: Number(result.affectedRows || 0)
  })
}))

router.get('/dashboard', asyncHandler(async (req, res) => {
  const customerId = req.user.customer_id
  const [summary] = await query(
    `SELECT
       (SELECT COUNT(*) FROM users WHERE customer_id = ? AND status = 'active') AS active_user_count,
       (SELECT COALESCE(SUM(amount_cents), 0) FROM account_transactions
        WHERE customer_id = ? AND type = 'recharge') AS total_recharge_cents,
       (SELECT COUNT(*) FROM deposit_refund_requests
        WHERE customer_id = ? AND status = 'pending') AS pending_refund_count`,
    [customerId, customerId, customerId]
  )
  res.json({
    activeUserCount: Number(summary.active_user_count),
    totalRechargeCents: Number(summary.total_recharge_cents),
    pendingRefundCount: Number(summary.pending_refund_count)
  })
}))

router.get('/users', asyncHandler(async (req, res) => {
  const keyword = String(req.query.q || '').trim()
  const params = [req.user.customer_id]
  let filterSql = ''

  if (keyword) {
    filterSql = ` AND (
      u.username LIKE ?
      OR u.display_name LIKE ?
      OR u.phone LIKE ?
    )`
    const likeKeyword = `%${keyword}%`
    params.push(likeKeyword, likeKeyword, likeKeyword)
  }

  const rows = await query(
    `SELECT u.id, u.username, u.role, u.display_name, u.status, u.balance_cents, u.created_at,
            u.phone, u.avatar_url,
            (SELECT COALESCE(SUM(t.amount_cents), 0) FROM account_transactions t
             WHERE t.customer_id = u.customer_id AND t.user_id = u.id AND t.type = 'recharge') AS total_recharge_cents,
            COALESCE(overdue.overdue_count, 0) AS overdue_count,
            COALESCE(overdue.overdue_cents, 0) AS overdue_cents,
            COUNT(v.id) AS vehicle_count,
            COALESCE(
              JSON_ARRAYAGG(
                CASE
                  WHEN v.id IS NULL THEN NULL
                  ELSE JSON_OBJECT(
                    'id', v.id,
                    'name', v.name,
                    'sn', v.sn,
                    'status', v.status,
                    'statusUpdatedAt', s.updated_at,
                    'bindingStartedAt', uv.created_at,
                    'leaseExpiresAt', uv.lease_expires_at,
                    'billingMode', 'day',
                    'billingAmountCents', b.amount_cents,
                    'billingEnabled', b.enabled,
                    'billingUpdatedAt', b.updated_at,
                    'lastPeriodKey', r.last_period_key
                  )
                END
              ),
              JSON_ARRAY()
            ) AS vehicles
     FROM users u
     LEFT JOIN user_vehicles uv ON uv.user_id = u.id
     LEFT JOIN vehicles v ON v.id = uv.vehicle_id AND v.customer_id = u.customer_id
     LEFT JOIN vehicle_status_latest s ON s.vehicle_id = v.id
     LEFT JOIN vehicle_billing_settings b ON b.vehicle_id = v.id
     LEFT JOIN (
       SELECT vehicle_id, mode, MAX(period_key) AS last_period_key
       FROM vehicle_billing_records
       GROUP BY vehicle_id, mode
     ) r ON r.vehicle_id = v.id AND r.mode = 'day'
     LEFT JOIN (
       SELECT customer_id, user_id, COUNT(*) AS overdue_count, COALESCE(SUM(amount_cents), 0) AS overdue_cents
       FROM vehicle_billing_records
       WHERE status = 'overdue'
       GROUP BY customer_id, user_id
     ) overdue ON overdue.customer_id = u.customer_id AND overdue.user_id = u.id
     WHERE u.customer_id = ? AND u.status = 'active'${filterSql}
     GROUP BY u.id
     ORDER BY u.created_at DESC, u.id DESC`,
    params
  )
  const now = Date.now()
  res.json({
    items: rows.map(({ phone, ...row }) => {
      const vehicles = parseJsonArray(row.vehicles).filter(Boolean).map(({ status, statusUpdatedAt, ...vehicle }) => ({
        ...vehicle,
        online: status === 'active' && isVehicleOnline(statusUpdatedAt, now),
        billingMode: 'day',
        billingAmountCents: vehicle.billingAmountCents ?? 0,
        ...buildNextBillingInfo({
          ...vehicle,
          balanceCents: row.balance_cents
        })
      }))
      const onlineVehicleCount = vehicles.filter((vehicle) => vehicle.online).length
      return {
        ...row,
        phone_masked: /^\d{11}$/.test(phone) ? `${phone.slice(0, 3)}****${phone.slice(-4)}` : '',
        total_recharge_cents: Number(row.total_recharge_cents),
        online_vehicle_count: onlineVehicleCount,
        offline_vehicle_count: vehicles.length - onlineVehicleCount,
        vehicles,
        vehicle_ids: vehicles.map((vehicle) => vehicle.id)
      }
    })
  })
}))

router.get('/transactions', asyncHandler(async (req, res) => {
  const limit = normalizeLimit(req.query.limit)
  const offset = normalizeOffset(req.query.offset)
  const keyword = String(req.query.q || '').trim()
  const params = [req.user.customer_id]
  let filterSql = ''
  if (keyword) {
    filterSql = ` AND (
      t.order_no LIKE ?
      OR r.order_no LIKE ?
      OR u.username LIKE ?
      OR u.display_name LIKE ?
      OR v.name LIKE ?
      OR v.sn LIKE ?
      OR t.title LIKE ?
    )`
    const likeKeyword = `%${keyword}%`
    params.push(likeKeyword, likeKeyword, likeKeyword, likeKeyword, likeKeyword, likeKeyword, likeKeyword)
  }

  const rows = await query(
    `SELECT t.id, t.user_id, t.order_no AS transaction_order_no, t.type, t.title, t.amount_cents, t.balance_after_cents,
            t.remark, t.created_at,
            u.username, u.display_name,
            r.vehicle_id AS source_vehicle_id,
            r.mode AS source_mode,
            r.period_key AS source_period_key,
            r.order_no AS source_order_no,
            r.amount_cents AS source_amount_cents,
            r.status AS source_status,
            v.name AS source_vehicle_name,
            v.sn AS source_vehicle_sn
     FROM account_transactions t
     JOIN users u ON u.id = t.user_id AND u.customer_id = t.customer_id
     LEFT JOIN vehicle_billing_records r
       ON r.customer_id = t.customer_id
      AND r.user_id = t.user_id
      AND (
        t.remark = CONCAT('vehicle ', r.vehicle_id, ' ', r.mode, ' ', r.period_key)
        OR t.remark = CONCAT('vehicle ', r.vehicle_id, ' ', r.period_key)
     )
     LEFT JOIN vehicles v ON v.id = r.vehicle_id
     WHERE t.customer_id = ?${filterSql}
     ORDER BY t.created_at DESC
     LIMIT ${limit + 1} OFFSET ${offset}`,
    params
  )
  const items = rows.slice(0, limit)

  res.json({
    items: items.map((row) => ({
      id: row.id,
      userId: row.user_id,
      username: row.username,
      displayName: row.display_name || row.username,
      type: row.type,
      title: row.title,
      amountCents: row.amount_cents,
      balanceAfterCents: row.balance_after_cents,
      remark: row.remark,
      orderNo: row.transaction_order_no || row.source_order_no || '',
      source: buildBillingSource({
        vehicle_id: row.source_vehicle_id,
        vehicle_name: row.source_vehicle_name,
        vehicle_sn: row.source_vehicle_sn,
        mode: row.source_mode,
        period_key: row.source_period_key,
        order_no: row.source_order_no,
        amount_cents: row.source_amount_cents,
        status: row.source_status
      }),
      createdAt: row.created_at
    })),
    page: {
      limit,
      offset,
      hasMore: rows.length > limit
    }
  })
}))

router.post('/users', asyncHandler(async (req, res) => {
  const { username, password, role = 'user', displayName = '', vehicleIds = [] } = req.body || {}
  if (!username || !password) {
    return res.status(400).json({ message: '账号和密码必填' })
  }
  if (!['admin', 'user'].includes(role)) {
    return res.status(400).json({ message: '角色不合法' })
  }

  const userId = newId()
  await withTransaction(async (connection) => {
    await connection.execute(
      `INSERT INTO users (id, customer_id, username, password_hash, role, display_name)
       VALUES (?, ?, ?, ?, ?, ?)`,
      [userId, req.user.customer_id, username, createPasswordHash(password), role, displayName]
    )
    await replaceUserVehicles(connection, req.user.customer_id, userId, vehicleIds)
  })
  const billingResult = await runBillingForUser(userId, req.user.customer_id)
  await publishVehicleStatusSnapshots(billingResult.vehicleIds)

  res.status(201).json({
    id: userId,
    billingResult: summarizeBillingChanges({}, billingResult)
  })
}))

router.put('/users/:userId', asyncHandler(async (req, res) => {
  const { displayName, role, status, password, vehicleIds } = req.body || {}
  const shouldInvalidateStatus = role !== undefined || status !== undefined || Array.isArray(vehicleIds)

  await withTransaction(async (connection) => {
    const fields = []
    const params = []

    if (displayName !== undefined) {
      fields.push('display_name = ?')
      params.push(displayName)
    }
    if (role !== undefined) {
      if (!['admin', 'user'].includes(role)) throw httpError(400, '角色不合法')
      fields.push('role = ?')
      params.push(role)
    }
    if (status !== undefined) {
      if (!['active', 'disabled'].includes(status)) throw httpError(400, '状态不合法')
      fields.push('status = ?')
      params.push(status)
    }
    if (password) {
      fields.push('password_hash = ?')
      params.push(createPasswordHash(password))
    }

    if (fields.length > 0) {
      params.push(req.params.userId, req.user.customer_id)
      await connection.execute(
        `UPDATE users SET ${fields.join(', ')} WHERE id = ? AND customer_id = ?`,
        params
      )
    }

    await releaseBindingsIfUserInactive(connection, req.user.customer_id, req.params.userId)

    if (Array.isArray(vehicleIds)) {
      await replaceUserVehicles(connection, req.user.customer_id, req.params.userId, vehicleIds)
    }
  })

  if (shouldInvalidateStatus) {
    invalidateUserStatusSubscriptions(req.params.userId)
  }
  const { vehicleIds: billedVehicleIds, result } = await reconcileUserBilling(req.params.userId, req.user.customer_id)
  await publishVehicleStatusSnapshots(billedVehicleIds)

  res.json({
    success: true,
    billingResult: result
  })
}))

router.delete('/users/:userId', asyncHandler(async (req, res) => {
  if (req.params.userId === req.user.id) {
    return res.status(400).json({ message: '不能移除当前登录账号' })
  }

  const removed = await withTransaction(async (connection) => {
    const [users] = await connection.execute(
      `SELECT id FROM users
       WHERE id = ? AND customer_id = ? AND status != 'disabled'
       LIMIT 1`,
      [req.params.userId, req.user.customer_id]
    )
    if (users.length === 0) return false

    await clearUserHenhouseAssignments(connection, req.user.customer_id, req.params.userId)
    await connection.execute(
      `DELETE uv FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.user_id = ? AND u.customer_id = ?`,
      [req.params.userId, req.user.customer_id]
    )
    await connection.execute(
      `UPDATE users
       SET status = 'disabled',
           username = ?,
           phone = '',
           email = ''
      WHERE id = ? AND customer_id = ?`,
      [`deleted_${req.params.userId.slice(0, 8)}_${Date.now()}`, req.params.userId, req.user.customer_id]
    )
    return true
  })

  if (!removed) {
    return res.status(404).json({ message: '用户不存在或无权管理' })
  }

  invalidateUserStatusSubscriptions(req.params.userId, '账号已被移除，实时状态连接已断开')
  res.json({ success: true })
}))

router.get('/vehicles', asyncHandler(async (req, res) => {
  const keyword = String(req.query.q || '').trim()
  const params = [req.user.customer_id]
  let filterSql = ''

  if (keyword) {
    filterSql = ` AND (
      v.name LIKE ?
      OR v.sn LIKE ?
      OR v.id LIKE ?
      OR v.remark LIKE ?
    )`
    const likeKeyword = `%${keyword}%`
    params.push(likeKeyword, likeKeyword, likeKeyword, likeKeyword)
  }

  const rows = await query(
    `SELECT v.id, v.name, v.sn, v.remark, v.status, v.last_online_at,
            v.binding_code AS bindingCode,
            s.overall_level, s.updated_at, s.status_json,
            'day' AS billing_mode, b.amount_cents AS billing_amount_cents, b.enabled AS billing_enabled,
            d.amount_cents AS deposit_amount_cents, d.paid_cents AS deposit_paid_cents,
            d.status AS deposit_status, d.remark AS deposit_remark
     FROM vehicles v
     LEFT JOIN vehicle_status_latest s ON s.vehicle_id = v.id
     LEFT JOIN vehicle_billing_settings b ON b.vehicle_id = v.id
     LEFT JOIN vehicle_deposits d ON d.vehicle_id = v.id
     WHERE v.customer_id = ?${filterSql}
     ORDER BY v.created_at DESC`,
    params
  )
  const now = Date.now()
  const items = rows.map(({ status_json: statusJson, ...row }) => {
    const online = row.status === 'active' && isVehicleOnline(row.updated_at, now)
    const status = online ? parseStatusJson(statusJson, { updatedAt: row.updated_at }) : null
    return {
      ...row,
      online,
      overallLevel: online ? (status?.overall?.level || row.overall_level || 'UNKNOWN') : 'UNKNOWN',
      batteryPercent: status?.battery?.percent ?? null,
      collectedEggsToday: status?.collectedEggsToday ?? status?.eggCount ?? status?.pickupCount ?? null
    }
  })
  res.json({ items })
}))

router.post('/vehicles', asyncHandler(async (req, res) => {
  const { name, sn, remark = '' } = req.body || {}
  if (!name || !sn) {
    return res.status(400).json({ message: '车辆名称和 SN 必填' })
  }

  const id = newId()
  await query(
    `INSERT INTO vehicles (id, public_id, customer_id, name, sn, remark)
     VALUES (?, ?, ?, ?, ?, ?)`,
    [id, newVehiclePublicId(), req.user.customer_id, name, sn, remark]
  )
  res.status(201).json({ id })
}))

router.post('/vehicles/:vehicleId/binding-code', asyncHandler(async (req, res) => {
  const bindingCode = newVehicleBindingCode()
  const result = await query(
    `UPDATE vehicles SET binding_code = ?, updated_at = updated_at
     WHERE id = ? AND customer_id = ?`,
    [bindingCode, req.params.vehicleId, req.user.customer_id]
  )
  if (result.affectedRows === 0) return res.status(404).json({ message: '车辆不存在或无权管理' })
  res.json({ bindingCode })
}))

router.put('/vehicles/:vehicleId', asyncHandler(async (req, res) => {
  const { name, remark, status } = req.body || {}
  const fields = []
  const params = []

  if (name !== undefined) {
    fields.push('name = ?')
    params.push(name)
  }
  if (remark !== undefined) {
    fields.push('remark = ?')
    params.push(remark)
  }
  if (status !== undefined) {
    if (!['active', 'disabled'].includes(status)) {
      return res.status(400).json({ message: '状态不合法' })
    }
    fields.push('status = ?')
    params.push(status)
  }

  if (fields.length === 0) return res.json({ success: true })

  params.push(req.params.vehicleId, req.user.customer_id)
  await query(
    `UPDATE vehicles SET ${fields.join(', ')} WHERE id = ? AND customer_id = ?`,
    params
  )
  if (status === 'disabled') {
    invalidateVehicleStatusSubscriptions(req.params.vehicleId, '车辆已禁用，实时状态连接已断开')
  }
  res.json({ success: true })
}))

router.delete('/vehicles/:vehicleId', asyncHandler(async (req, res) => {
  const result = await query(
    `DELETE FROM vehicles WHERE id = ? AND customer_id = ?`,
    [req.params.vehicleId, req.user.customer_id]
  )

  if (result.affectedRows === 0) {
    return res.status(404).json({ message: '车辆不存在或无权管理' })
  }

  invalidateVehicleStatusSubscriptions(req.params.vehicleId, '车辆已移除，实时状态连接已断开')
  res.json({ success: true })
}))

router.post('/vehicles/:vehicleId/auth-key', asyncHandler(async (req, res) => {
  const { secret } = req.body || {}
  if (!secret) {
    return res.status(400).json({ message: '密钥必填' })
  }

  const vehicles = await query(
    `SELECT v.id, d.amount_cents AS deposit_amount_cents, d.status AS deposit_status
     FROM vehicles v
     LEFT JOIN vehicle_deposits d ON d.vehicle_id = v.id
     WHERE v.id = ? AND v.customer_id = ?
     LIMIT 1`,
    [req.params.vehicleId, req.user.customer_id]
  )
  if (vehicles.length === 0) {
    return res.status(404).json({ message: '车辆不存在或无权管理' })
  }

  await query(
    `INSERT INTO vehicle_auth_keys (vehicle_id, auth_key_hash)
     VALUES (?, ?)
     ON DUPLICATE KEY UPDATE auth_key_hash = VALUES(auth_key_hash), status = 'active'`,
    [req.params.vehicleId, createPasswordHash(secret)]
  )

  res.json({ success: true })
}))

router.put('/users/:userId/vehicles/:vehicleId/lease', asyncHandler(async (req, res) => {
  const { userId, vehicleId } = req.params
  const result = await updateAssignedVehicleLease({
    userId,
    vehicleId,
    customerId: req.user.customer_id,
    value: req.body?.leaseExpiresAt
  })
  res.json(result)
}))

router.post('/users/:userId/vehicles', asyncHandler(async (req, res) => {
  const { vehicleIds = [] } = req.body || {}
  await withTransaction(async (connection) => {
    await replaceUserVehicles(connection, req.user.customer_id, req.params.userId, vehicleIds)
  })
  invalidateUserStatusSubscriptions(req.params.userId)
  const { vehicleIds: billedVehicleIds, result } = await reconcileUserBilling(req.params.userId, req.user.customer_id)
  await publishVehicleStatusSnapshots(billedVehicleIds)
  res.json({
    success: true,
    billingResult: result
  })
}))

async function replaceUserVehicles(connection, customerId, userId, vehicleIds) {
  const [users] = await connection.execute(
    `SELECT id, role, status FROM users WHERE id = ? AND customer_id = ? LIMIT 1`,
    [userId, customerId]
  )
  if (users.length === 0) {
    throw httpError(404, '用户不存在或无权管理')
  }
  const user = users[0]

  if (user.role !== 'user' || user.status !== 'active') {
    await clearUserHenhouseAssignments(connection, customerId, userId)
    await connection.execute(
      `DELETE uv FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.user_id = ? AND u.customer_id = ?`,
      [userId, customerId]
    )
    return
  }

  if (!Array.isArray(vehicleIds) || vehicleIds.length === 0) {
    await clearUserHenhouseAssignments(connection, customerId, userId)
    await connection.execute(
      `DELETE uv FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.user_id = ? AND u.customer_id = ?`,
      [userId, customerId]
    )
    return
  }

  const [vehicles] = await connection.execute(
    `SELECT id FROM vehicles
     WHERE customer_id = ? AND id IN (${vehicleIds.map(() => '?').join(',')})`,
    [customerId, ...vehicleIds]
  )

  if (vehicles.length === 0) {
    await clearUserHenhouseAssignments(connection, customerId, userId)
    await connection.execute(
      `DELETE uv FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.user_id = ? AND u.customer_id = ?`,
      [userId, customerId]
    )
    return
  }

  await releaseInactiveVehicleBindings(
    connection,
    customerId,
    vehicles.map((vehicle) => vehicle.id)
  )

  const [existingRows] = await connection.execute(
    `SELECT vehicle_id
     FROM user_vehicles
     WHERE user_id = ?`,
    [userId]
  )
  const existingVehicleIds = new Set(existingRows.map((row) => row.vehicle_id))

  if (user.role === 'user' && vehicles.length > 0) {
    const [conflicts] = await connection.execute(
      `SELECT uv.vehicle_id
       FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE u.customer_id = ?
         AND u.role = 'user'
         AND uv.user_id != ?
         AND uv.vehicle_id IN (${vehicles.map(() => '?').join(',')})`,
      [customerId, userId, ...vehicles.map((vehicle) => vehicle.id)]
    )
    if (conflicts.length > 0) {
      throw httpError(409, '同一辆车只能绑定一个普通用户')
    }
  }

  const keepVehicleIds = vehicles.map((vehicle) => vehicle.id)
  await clearUserHenhouseAssignments(connection, customerId, userId, keepVehicleIds)
  await connection.execute(
    `DELETE uv FROM user_vehicles uv
     JOIN users u ON u.id = uv.user_id
     WHERE uv.user_id = ?
       AND u.customer_id = ?
       AND uv.vehicle_id NOT IN (${keepVehicleIds.map(() => '?').join(',')})`,
    [userId, customerId, ...keepVehicleIds]
  )

  for (const vehicle of vehicles) {
    await connection.execute(
      `INSERT IGNORE INTO user_vehicles (user_id, vehicle_id) VALUES (?, ?)`,
      [userId, vehicle.id]
    )
    if (!existingVehicleIds.has(vehicle.id)) {
      await connection.execute(
        `UPDATE user_vehicles
         SET created_at = NOW()
         WHERE user_id = ? AND vehicle_id = ?`,
        [userId, vehicle.id]
      )
    }
  }
}

async function releaseBindingsIfUserInactive(connection, customerId, userId) {
  const [users] = await connection.execute(
    `SELECT id, role, status FROM users WHERE id = ? AND customer_id = ? LIMIT 1`,
    [userId, customerId]
  )
  const user = users[0]
  if (!user) throw httpError(404, '用户不存在或无权管理')
  if (user.role === 'user' && user.status === 'active') return

  await clearUserHenhouseAssignments(connection, customerId, userId)
  await connection.execute(
    `DELETE uv FROM user_vehicles uv
     JOIN users u ON u.id = uv.user_id
     WHERE uv.user_id = ? AND u.customer_id = ?`,
    [userId, customerId]
  )
}

async function releaseInactiveVehicleBindings(connection, customerId, vehicleIds) {
  if (!vehicleIds.length) return
  await clearInactiveUserHenhouseAssignments(connection, customerId, vehicleIds)
  await connection.execute(
    `DELETE uv FROM user_vehicles uv
     JOIN users u ON u.id = uv.user_id
     WHERE u.customer_id = ?
       AND uv.vehicle_id IN (${vehicleIds.map(() => '?').join(',')})
       AND (u.status != 'active' OR u.role != 'user')`,
    [customerId, ...vehicleIds]
  )
}

async function clearUserHenhouseAssignments(connection, customerId, userId, keepVehicleIds = []) {
  const keepIds = Array.isArray(keepVehicleIds) ? keepVehicleIds.filter(Boolean) : []
  const keepSql = keepIds.length ? ` AND v.id NOT IN (${keepIds.map(() => '?').join(',')})` : ''
  await connection.execute(
    `UPDATE vehicles v
     JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
     JOIN henhouses h ON h.id = v.henhouse_id AND h.user_id = ? AND h.customer_id = ?
     SET v.henhouse_id = NULL
     WHERE v.customer_id = ?${keepSql}`,
    [userId, userId, customerId, customerId, ...keepIds]
  )
}

async function clearInactiveUserHenhouseAssignments(connection, customerId, vehicleIds) {
  if (!vehicleIds.length) return
  await connection.execute(
    `UPDATE vehicles v
     JOIN user_vehicles uv ON uv.vehicle_id = v.id
     JOIN users u ON u.id = uv.user_id AND u.customer_id = ?
     JOIN henhouses h ON h.id = v.henhouse_id AND h.user_id = uv.user_id AND h.customer_id = ?
     SET v.henhouse_id = NULL
     WHERE v.customer_id = ?
       AND uv.vehicle_id IN (${vehicleIds.map(() => '?').join(',')})
       AND (u.status != 'active' OR u.role != 'user')`,
    [customerId, customerId, customerId, ...vehicleIds]
  )
}

function parseJsonArray(value) {
  if (Array.isArray(value)) return value
  if (!value) return []
  try {
    return JSON.parse(value)
  } catch {
    return []
  }
}

function normalizeLimit(value) {
  const limit = Number.parseInt(value, 10)
  if (!Number.isFinite(limit) || limit <= 0) return 50
  return Math.min(limit, 50)
}

function normalizeOffset(value) {
  const offset = Number.parseInt(value, 10)
  if (!Number.isFinite(offset) || offset < 0) return 0
  return offset
}

export default router
