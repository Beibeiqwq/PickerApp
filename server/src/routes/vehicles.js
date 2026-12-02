import { Router } from 'express'
import { authenticate, requireVehicleAccess } from '../middleware/auth.js'
import { query, withTransaction } from '../db.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { httpError } from '../utils/httpError.js'
import {
  buildNextBillingInfo,
  fetchOverdueByVehicle,
  fetchOverdueItemsForVehicle,
  isVehicleBillingBlocked,
  normalizeBillingState,
  runBillingForUser
} from '../services/billingService.js'
import {
  createDepositBlockedStatus,
  fetchDepositStates,
  getVehicleDepositState
} from '../services/depositService.js'
import { parseStatusJson } from '../utils/statusNormalizer.js'
import { isVehicleOnline, vehicleOnlineRemainingMs } from '../utils/vehicleOnline.js'
import { publishVehicleStatusSnapshots, statusForClient } from '../ws/statusHub.js'

const router = Router()

router.use(authenticate)

router.get('/', asyncHandler(async (req, res) => {
  const isAdmin = req.user.role === 'admin'
  const henhouseId = String(req.query.henhouseId || '').trim()
  const unassigned = req.query.unassigned === '1' || req.query.unassigned === 'true'
  const params = [req.user.id, req.user.id, req.user.id, req.user.customer_id]
  let sql = `
    SELECT v.id, v.public_id, v.binding_code, v.henhouse_id, v.name, v.sn, v.remark, v.status, v.last_online_at,
           h.name AS henhouse_name,
           s.overall_level, s.updated_at, s.status_json,
           'day' AS billing_mode, b.amount_cents AS billing_amount_cents,
           b.enabled AS billing_enabled, b.updated_at AS billing_updated_at,
           user_uv.remark AS user_remark, user_uv.created_at AS binding_started_at,
           user_uv.lease_expires_at AS lease_expires_at,
           login_user.balance_cents, r.last_period_key
    FROM vehicles v
    LEFT JOIN henhouses h ON h.id = v.henhouse_id AND h.customer_id = v.customer_id AND h.user_id = ? AND h.status != 'disabled'
    LEFT JOIN vehicle_status_latest s ON s.vehicle_id = v.id
    LEFT JOIN vehicle_billing_settings b ON b.vehicle_id = v.id
    LEFT JOIN user_vehicles user_uv ON user_uv.vehicle_id = v.id AND user_uv.user_id = ?
    LEFT JOIN users login_user ON login_user.id = ? AND login_user.customer_id = v.customer_id
    LEFT JOIN (
      SELECT vehicle_id, mode, MAX(period_key) AS last_period_key
      FROM vehicle_billing_records
      GROUP BY vehicle_id, mode
    ) r ON r.vehicle_id = v.id AND r.mode = 'day'
    WHERE v.customer_id = ? AND v.status != 'disabled'
  `

  if (henhouseId) {
    sql += ' AND v.henhouse_id = ?'
    params.push(henhouseId)
  }

  if (unassigned) {
    sql += ' AND v.henhouse_id IS NULL'
  }

  if (!isAdmin) {
    sql += ` AND EXISTS (
      SELECT 1 FROM user_vehicles uv
      WHERE uv.vehicle_id = v.id AND uv.user_id = ?
    )`
    params.push(req.user.id)
  }

  sql += ' ORDER BY v.created_at DESC'

  const rows = await query(sql, params)
  const vehicleIds = rows.map((row) => row.id)
  const overdueMap = await fetchOverdueByVehicle(vehicleIds, billingScopeFor(req.user))
  const depositMap = await fetchDepositStates(vehicleIds, { customerId: req.user.customer_id })
  const items = rows.map((row) => {
    const online = isVehicleOnline(row.updated_at)
    const status = online ? parseStatusJson(row.status_json, { updatedAt: row.updated_at }) : null
    const billingState = normalizeBillingState(row.id, overdueMap)
    const depositState = depositMap.get(row.id) || {}
    const nextBillingInfo = buildNextBillingInfo({
      ...row,
      ...depositState
    })
    return {
      id: isAdmin ? row.id : row.public_id,
      bindingCode: row.binding_code || '',
      henhouseId: row.henhouse_id || '',
      henhouseName: row.henhouse_name || '',
      name: row.name,
      sn: row.sn,
      ...(isAdmin ? { remark: row.remark } : {}),
      userRemark: row.user_remark || '',
      status: row.status,
      online,
      overallLevel: online ? (status?.overall?.level || row.overall_level || 'UNKNOWN') : 'UNKNOWN',
      batteryPercent: status?.battery?.percent ?? null,
      billingMode: row.billing_mode || 'day',
      billingAmountCents: row.billing_amount_cents ?? 0,
      leaseExpiresAt: row.lease_expires_at || null,
      ...nextBillingInfo,
      ...billingState,
      ...depositState,
      workProgress: normalizeWorkProgress(status?.workProgress),
      lastOnlineAt: row.last_online_at,
      updatedAt: row.updated_at
    }
  })

  res.json({ items, stats: buildVehicleStats(items) })
}))

router.put('/:vehicleId/remark', requireVehicleAccess, asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员请在车辆管理中修改全局备注' })
  }

  const remark = String(req.body?.remark || '').trim().slice(0, 255)
  const result = await query(
    `UPDATE user_vehicles
     SET remark = ?
     WHERE user_id = ? AND vehicle_id = ?`,
    [remark, req.user.id, req.vehicleId]
  )
  if (result.affectedRows === 0) {
    return res.status(404).json({ message: '绑定关系不存在' })
  }

  res.json({ success: true, remark })
}))

router.post('/bind', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员无需自助绑定车辆' })
  }

  const bindingCode = String(req.body?.bindingCode ?? req.body?.vehicleId ?? '').trim().toLowerCase()
  if (!/^[0-9a-f]{24}$/.test(bindingCode)) {
    return res.status(400).json({ message: '请输入有效的车辆绑定码' })
  }
  const hasLeaseExpiresAt = Object.prototype.hasOwnProperty.call(req.body || {}, 'leaseExpiresAt')
  const leaseExpiresAt = hasLeaseExpiresAt ? normalizeLeaseExpiresAt(req.body.leaseExpiresAt) : null

  const vehicle = await withTransaction(async (connection) => {
    const [vehicles] = await connection.execute(
      `SELECT id, public_id, name, sn, henhouse_id
       FROM vehicles
       WHERE binding_code = ? AND customer_id = ? AND status = 'active'
       LIMIT 1 FOR UPDATE`,
      [bindingCode, req.user.customer_id]
    )
    const selected = vehicles[0]
    if (!selected) throw httpError(404, '绑定码无效或已失效')

    await connection.execute(
      `DELETE uv FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.vehicle_id = ? AND u.customer_id = ?
         AND (u.status != 'active' OR u.role != 'user')`,
      [selected.id, req.user.customer_id]
    )
    const [bindings] = await connection.execute(
      `SELECT user_id FROM user_vehicles WHERE vehicle_id = ? FOR UPDATE`,
      [selected.id]
    )
    if (bindings.some((binding) => binding.user_id !== req.user.id)) {
      throw httpError(409, '该车辆已被其他用户绑定')
    }

    await connection.execute(
      `INSERT INTO user_vehicles (user_id, vehicle_id, lease_expires_at)
       VALUES (?, ?, ?)
       ON DUPLICATE KEY UPDATE
         lease_expires_at = CASE WHEN ? = 1 THEN VALUES(lease_expires_at) ELSE lease_expires_at END`,
      [req.user.id, selected.id, leaseExpiresAt, hasLeaseExpiresAt ? 1 : 0]
    )
    return selected
  })
  await publishVehicleStatusSnapshots([vehicle.id])
  const depositState = await getVehicleDepositState(vehicle.id, { customerId: req.user.customer_id })

  res.json({
    success: true,
    vehicle: {
      id: vehicle.public_id,
      name: vehicle.name,
      sn: vehicle.sn,
      bindingCode,
      henhouseId: vehicle.henhouse_id || '',
      henhouseName: '',
      leaseExpiresAt,
      ...depositState
    }
  })
}))

router.put('/:vehicleId/lease', requireVehicleAccess, asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员无需设置用户租赁截止日期' })
  }

  const leaseExpiresAt = normalizeLeaseExpiresAt(req.body?.leaseExpiresAt)
  const bindings = await query(
    `SELECT 1
     FROM user_vehicles uv
     JOIN vehicles v ON v.id = uv.vehicle_id
     WHERE uv.user_id = ?
       AND uv.vehicle_id = ?
       AND v.customer_id = ?
       AND v.status != 'disabled'
     LIMIT 1`,
    [req.user.id, req.vehicleId, req.user.customer_id]
  )
  if (bindings.length === 0) {
    return res.status(404).json({ message: '绑定关系不存在' })
  }

  await query(
    `UPDATE user_vehicles uv
     JOIN vehicles v ON v.id = uv.vehicle_id
     SET uv.lease_expires_at = ?
     WHERE uv.user_id = ?
       AND uv.vehicle_id = ?
       AND v.customer_id = ?
       AND v.status != 'disabled'`,
    [leaseExpiresAt, req.user.id, req.vehicleId, req.user.customer_id]
  )

  const billingResult = await runBillingForUser(req.user.id, req.user.customer_id)
  await publishVehicleStatusSnapshots(billingResult.vehicleIds)

  const { vehicleIds, ...billing } = billingResult
  res.json({ success: true, leaseExpiresAt, billingResult: billing })
}))

router.get('/:vehicleId/status', requireVehicleAccess, asyncHandler(async (req, res) => {
  const billingScope = billingScopeFor(req.user)
  let billingState = await isVehicleBillingBlocked(req.vehicleId, billingScope)
  if (billingState.billingBlocked) {
    billingState = {
      ...billingState,
      overdueItems: await fetchOverdueItemsForVehicle(req.vehicleId, billingScope)
    }
  }
  const depositState = await getVehicleDepositState(req.vehicleId, { customerId: req.user.customer_id })

  if (req.user.role !== 'admin' && depositState.depositBlocked) {
    return res.json({
      data: {
        ...createDepositBlockedStatus(req.params.vehicleId, depositState),
        ...billingState
      }
    })
  }

  if (req.user.role !== 'admin' && billingState.billingBlocked) {
    return res.json({
      data: {
        ...createBillingBlockedStatus(req.params.vehicleId, billingState),
        ...depositState
      }
    })
  }

  const rows = await query(
    `SELECT status_json, overall_level, updated_at
     FROM vehicle_status_latest
     WHERE vehicle_id = ?
     LIMIT 1`,
    [req.vehicleId]
  )

  if (rows.length === 0) {
    return res.json({
      data: createOfflineStatus(req.params.vehicleId, '-', { ...billingState, ...depositState }, '等待数据')
    })
  }

  const onlineRemainingMs = vehicleOnlineRemainingMs(rows[0].updated_at)
  if (!onlineRemainingMs) {
    return res.json({
      data: createOfflineStatus(req.params.vehicleId, rows[0].updated_at, { ...billingState, ...depositState }, '车辆离线')
    })
  }

  const latestStatus = parseStatusJson(rows[0].status_json, {
    vehicleId: req.params.vehicleId,
    connected: true,
    updatedAt: rows[0].updated_at
  })

  res.json({
    data: {
      ...statusForClient(
        latestStatus || createOfflineStatus(req.params.vehicleId, rows[0].updated_at, {}, '等待数据'),
        req.params.vehicleId, req.user.role, req.vehicleId
      ),
      connected: true,
      updatedAt: rows[0].updated_at,
      onlineRemainingMs,
      ...billingState,
      ...depositState
    }
  })
}))

function createBillingBlockedStatus(vehicleId, billingState) {
  return {
    vehicleId,
    connected: false,
    updatedAt: '-',
    overall: { level: 'ERROR', text: billingState.billingReason || '欠费暂停' },
    battery: { percent: 0, level: 'UNKNOWN' },
    devices: [],
    arm: {
      serviceAvailable: false,
      level: 'UNKNOWN',
      normal: false,
      faulty: false,
      mainArmCount: 7,
      fault: { names: [], faultBits: 0 },
      mainArms: [],
      peripherals: [],
      isArmNormal: false,
      isArmFaulty: false,
      armName: '-',
      faultBits: 0,
      details: []
    },
    route: {},
    ...billingState
  }
}

function createOfflineStatus(vehicleId, updatedAt, billingState, text = '车辆离线') {
  return {
    vehicleId,
    connected: false,
    updatedAt,
    overall: { level: 'UNKNOWN', text },
    battery: { percent: null, level: 'UNKNOWN' },
    devices: [],
    arm: {
      serviceAvailable: false,
      level: 'UNKNOWN',
      normal: false,
      faulty: false,
      mainArmCount: 7,
      fault: { names: [], faultBits: 0 },
      mainArms: [],
      peripherals: [],
      isArmNormal: false,
      isArmFaulty: false,
      armName: '-',
      faultBits: 0,
      details: []
    },
    route: {
      enabled: false,
      actionServerAvailable: false,
      state: 'UNKNOWN',
      stage: '-',
      message: '-',
      lastNodeId: 0,
      nextNodeId: 0,
      currentEdgeId: 0,
      rerouted: false
    },
    ...billingState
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

function normalizeLeaseExpiresAt(value) {
  const text = String(value || '').trim()
  if (!text) return null
  const match = text.match(/^(\d{4})-(\d{2})-(\d{2})$/)
  if (!match) {
    throw Object.assign(new Error('租赁截止日期不合法'), { status: 400 })
  }

  const year = Number(match[1])
  const month = Number(match[2])
  const day = Number(match[3])
  const date = new Date(year, month - 1, day, 23, 59, 59)
  if (
    Number.isNaN(date.getTime()) ||
    date.getFullYear() !== year ||
    date.getMonth() !== month - 1 ||
    date.getDate() !== day
  ) {
    throw Object.assign(new Error('租赁截止日期不合法'), { status: 400 })
  }

  const now = new Date()
  const todayStart = new Date(now.getFullYear(), now.getMonth(), now.getDate())
  if (date < todayStart) {
    throw Object.assign(new Error('租赁截止日期不能早于今天'), { status: 400 })
  }

  return `${text} 23:59:59`
}

function buildVehicleStats(items) {
  const batteryValues = items
    .map((item) => item.batteryPercent)
    .filter((value) => typeof value === 'number' && !Number.isNaN(value))
  const warning = items.filter((item) => item.overallLevel === 'WARN').length
  const error = items.filter((item) => item.overallLevel === 'ERROR' || item.billingBlocked || item.depositBlocked).length

  return {
    total: items.length,
    online: items.filter((item) => item.online).length,
    offline: items.filter((item) => !item.online).length,
    warning,
    error,
    averageBatteryPercent: batteryValues.length
      ? Math.round((batteryValues.reduce((sum, value) => sum + value, 0) / batteryValues.length) * 10) / 10
      : null
  }
}

function billingScopeFor(user) {
  if (user.role === 'admin') {
    return { customerId: user.customer_id }
  }
  return { userId: user.id, customerId: user.customer_id }
}

export default router
