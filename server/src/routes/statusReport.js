import { Router } from 'express'
import { query, withTransaction } from '../db.js'
import { authenticate, requireAdmin } from '../middleware/auth.js'
import { createPasswordHash, verifyPassword } from '../utils/password.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { publishVehicleStatus } from '../ws/statusHub.js'
import { normalizeStatusPayload } from '../utils/statusNormalizer.js'
import { createConnectionExecutor, createVehicleAlertMessages } from '../services/messageService.js'
import {
  createFaultStatusMessages,
  processVehicleAutomaticEvents
} from '../services/automaticMessageService.js'

const router = Router()
const STATUS_LOG_INTERVAL_MS = 5 * 60 * 1000

router.post('/report', asyncHandler(async (req, res) => {
  const { vehicleId, authKey, status } = req.body || {}
  if (!vehicleId || !authKey || !status) {
    return res.status(400).json({ message: 'vehicleId、authKey、status 必填' })
  }

  const keyRows = await query(
    `SELECT auth_key_hash, status
     FROM vehicle_auth_keys
     WHERE vehicle_id = ?
     LIMIT 1`,
    [vehicleId]
  )

  const key = keyRows[0]
  if (!key || key.status !== 'active' || !verifyPassword(authKey, key.auth_key_hash)) {
    return res.status(401).json({ message: '车辆认证失败' })
  }

  const reportedAt = new Date()
  const normalized = normalizeStatusPayload(status, { vehicleId, connected: true, updatedAt: reportedAt })
  const overallLevel = normalized.overall?.level || 'UNKNOWN'
  const statusJson = JSON.stringify(normalized)

  await query(
    `INSERT INTO vehicle_status_latest (vehicle_id, status_json, overall_level, updated_at)
     VALUES (?, ?, ?, NOW())
     ON DUPLICATE KEY UPDATE
       status_json = VALUES(status_json),
       overall_level = VALUES(overall_level),
       updated_at = VALUES(updated_at)`,
    [vehicleId, statusJson, overallLevel]
  )
  await query(
    `UPDATE vehicles SET last_online_at = NOW() WHERE id = ?`,
    [vehicleId]
  )
  if (await shouldWriteStatusLog(vehicleId, overallLevel)) {
    await query(
      `INSERT INTO vehicle_status_logs (vehicle_id, overall_level, status_json)
       VALUES (?, ?, ?)`,
      [vehicleId, overallLevel, statusJson]
    )
  }
  await processVehicleAutomaticEvents(vehicleId, normalized, reportedAt)
  await syncFaultAndMessage(vehicleId, normalized, overallLevel)

  await publishVehicleStatus(vehicleId, normalized)
  res.json({ success: true })
}))

router.post('/keys/:vehicleId/reset', authenticate, requireAdmin, asyncHandler(async (req, res) => {
  const { secret } = req.body || {}
  if (!secret) return res.status(400).json({ message: 'secret 必填' })

  const vehicles = await query(
    `SELECT id FROM vehicles WHERE id = ? AND customer_id = ? LIMIT 1`,
    [req.params.vehicleId, req.user.customer_id]
  )
  if (vehicles.length === 0) {
    return res.status(403).json({ message: '无权管理该车辆' })
  }

  await query(
    `INSERT INTO vehicle_auth_keys (vehicle_id, auth_key_hash)
     VALUES (?, ?)
     ON DUPLICATE KEY UPDATE auth_key_hash = VALUES(auth_key_hash), status = 'active'`,
    [req.params.vehicleId, createPasswordHash(secret)]
  )
  res.json({ success: true })
}))

async function shouldWriteStatusLog(vehicleId, overallLevel) {
  const rows = await query(
    `SELECT overall_level, created_at
     FROM vehicle_status_logs
     WHERE vehicle_id = ?
     ORDER BY created_at DESC, id DESC
     LIMIT 1`,
    [vehicleId]
  )
  const latest = rows[0]
  if (!latest) return true
  if ((latest.overall_level || 'UNKNOWN') !== overallLevel) return true
  return Date.now() - new Date(latest.created_at).getTime() >= STATUS_LOG_INTERVAL_MS
}

async function syncFaultAndMessage(vehicleId, status, overallLevel) {
  const rows = await query(
    `SELECT customer_id, name, sn
     FROM vehicles
     WHERE id = ?
     LIMIT 1`,
    [vehicleId]
  )
  const vehicle = rows[0]
  if (!vehicle) return

  if (overallLevel === 'ERROR' || overallLevel === 'WARN') {
    const level = overallLevel === 'ERROR' ? 'danger' : 'warn'
    const title = status.overall?.text || (overallLevel === 'ERROR' ? '小车故障' : '小车告警')
    const description = buildFaultDescription(status)
    const existingFault = await findOpenFault(vehicleId, level, title, description)
    if (existingFault) {
      await query(
        `UPDATE vehicle_faults SET updated_at = NOW() WHERE id = ?`,
        [existingFault.id]
      )
      return
    }

    const faultResult = await query(
      `INSERT INTO vehicle_faults
        (customer_id, vehicle_id, level, title, description, status)
       VALUES (?, ?, ?, ?, ?, 'open')`,
      [vehicle.customer_id, vehicleId, level, title, description]
    )
    await createVehicleAlertMessages({
      customerId: vehicle.customer_id,
      vehicleId,
      faultId: faultResult.insertId,
      level,
      title: `${vehicle.name || vehicle.sn}状态异常`,
      content: description || title
    })
    return
  }

  if (overallLevel === 'OK') {
    await resolveVehicleFaults(vehicle)
  }
}

async function resolveVehicleFaults(vehicle) {
  await withTransaction(async (connection) => {
    const [faults] = await connection.execute(
      `SELECT id, title
       FROM vehicle_faults
       WHERE vehicle_id = ? AND status != 'resolved'
       FOR UPDATE`,
      [vehicle.id]
    )
    if (faults.length === 0) return

    await connection.execute(
      `UPDATE vehicle_faults
       SET status = 'resolved', handler_user_id = NULL, resolved_at = NOW()
       WHERE vehicle_id = ? AND status != 'resolved'`,
      [vehicle.id]
    )
    const execute = createConnectionExecutor(connection)
    for (const fault of faults) {
      await createFaultStatusMessages({
        ...fault,
        customer_id: vehicle.customer_id,
        vehicle_id: vehicle.id,
        vehicle_name: vehicle.name,
        vehicle_sn: vehicle.sn
      }, 'resolved', execute)
    }
  })
}

async function findOpenFault(vehicleId, level, title, description) {
  const rows = await query(
    `SELECT id
     FROM vehicle_faults
     WHERE vehicle_id = ?
       AND level = ?
       AND title = ?
       AND description = ?
       AND status != 'resolved'
     ORDER BY updated_at DESC, id DESC
     LIMIT 1`,
    [vehicleId, level, title, description]
  )
  return rows[0] || null
}

function buildFaultDescription(status) {
  const parts = []
  ;(status.devices || []).forEach((item) => {
    if (item.level && item.level !== 'OK') parts.push(`${item.name}: ${item.level}`)
  })
  ;(status.arm?.details || []).forEach((item) => {
    if (item.level && item.level !== 'OK') parts.push(`${item.name}: ${item.message || item.level}`)
  })
  if (status.billingMessage) parts.push(status.billingMessage)
  return parts.join('；') || status.overall?.text || ''
}

export default router
