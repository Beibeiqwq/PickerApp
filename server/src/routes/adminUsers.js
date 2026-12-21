import { Router } from 'express'
import { query, withTransaction } from '../db.js'
import { newId } from '../utils/ids.js'
import { createPasswordHash } from '../utils/password.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { httpError } from '../utils/httpError.js'
import { isVehicleOnline } from '../utils/vehicleOnline.js'
import { updateAssignedVehicleLease } from '../services/leaseService.js'
import { bindUserVehicleByCode, clearUserHenhouseAssignments, releaseBindingsIfUserInactive, replaceUserVehicles, unbindUserVehicle } from '../services/vehicleBindingService.js'
import { buildNextBillingInfo, reconcileUserBilling, runBillingForUser, summarizeBillingChanges } from '../services/billingService.js'
import { invalidateUserStatusSubscriptions, publishVehicleStatusSnapshots } from '../ws/statusHub.js'

const router = Router()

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
                    'bindingCode', v.binding_code,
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

router.post('/users/:userId/vehicles/bind', asyncHandler(async (req, res) => {
  const { userId } = req.params
  const customerId = req.user.customer_id
  const bindingCode = String(req.body?.bindingCode || '').trim().toLowerCase()
  if (!/^[0-9a-f]{24}$/.test(bindingCode)) throw httpError(400, '请输入有效的车辆绑定码')
  const vehicleId = await withTransaction((connection) =>
    bindUserVehicleByCode(connection, customerId, { userId, bindingCode }))
  invalidateUserStatusSubscriptions(userId)
  const { vehicleIds, result } = await reconcileUserBilling(userId, customerId)
  await publishVehicleStatusSnapshots([vehicleId, ...vehicleIds])
  res.json({ success: true, billingResult: result })
}))

router.delete('/users/:userId/vehicles/:vehicleId', asyncHandler(async (req, res) => {
  const { userId, vehicleId } = req.params
  const customerId = req.user.customer_id
  await withTransaction((connection) => unbindUserVehicle(connection, customerId, { userId, vehicleId }))
  invalidateUserStatusSubscriptions(userId)
  const { vehicleIds, result } = await reconcileUserBilling(userId, customerId)
  await publishVehicleStatusSnapshots([vehicleId, ...vehicleIds])
  res.json({ success: true, billingResult: result })
}))

function parseJsonArray(value) {
  if (Array.isArray(value)) return value
  if (!value) return []
  try {
    return JSON.parse(value)
  } catch {
    return []
  }
}

export default router
