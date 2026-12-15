import { Router } from 'express'
import { query, withTransaction } from '../db.js'
import { authenticate, requireAdmin } from '../middleware/auth.js'
import { createPasswordHash, verifyPasswordAsync } from '../utils/password.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { publishVehicleStatus } from '../ws/statusHub.js'
import { normalizeStatusPayload } from '../utils/statusNormalizer.js'
import { createConnectionExecutor, createVehicleAlertMessages } from '../services/messageService.js'
import {
  createFaultStatusMessages,
  processVehicleAutomaticEvents
} from '../services/automaticMessageService.js'

const router = Router()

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
  if (!key || key.status !== 'active' || !(await verifyPasswordAsync(authKey, key.auth_key_hash))) {
    return res.status(401).json({ message: '车辆认证失败' })
  }

  const normalized = await withTransaction(async (connection) => {
    const execute = createConnectionExecutor(connection)
    // Serialize reports and fault changes for this vehicle. Recheck the key after async verification.
    const [vehicle] = await execute(
      `SELECT v.id, v.customer_id, v.name, v.sn, v.status
       FROM vehicles v
       STRAIGHT_JOIN vehicle_auth_keys k ON k.vehicle_id = v.id
       WHERE v.id = ? AND k.status = 'active' AND k.auth_key_hash = ?
       FOR UPDATE`,
      [vehicleId, key.auth_key_hash]
    )
    if (!vehicle) return null

    const reportedAt = new Date()
    const snapshot = normalizeStatusPayload(status, { vehicleId, connected: true, updatedAt: reportedAt })
    const overallLevel = snapshot.overall?.level || 'UNKNOWN'
    await saveVehicleStatus(execute, vehicle.id, snapshot, overallLevel)
    if (vehicle.status !== 'disabled') {
      await processVehicleAutomaticEvents(vehicle, snapshot, reportedAt, execute)
    }
    await syncFaultAndMessage(execute, vehicle, snapshot, overallLevel)
    return snapshot
  })
  if (!normalized) {
    return res.status(401).json({ message: '车辆认证失败' })
  }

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

async function saveVehicleStatus(execute, vehicleId, snapshot, overallLevel) {
  const statusJson = JSON.stringify(snapshot)
  await execute(
    `INSERT INTO vehicle_status_latest (vehicle_id, status_json, overall_level, updated_at)
     VALUES (?, ?, ?, NOW())
     ON DUPLICATE KEY UPDATE
       status_json = VALUES(status_json),
       overall_level = VALUES(overall_level),
       updated_at = VALUES(updated_at)`,
    [vehicleId, statusJson, overallLevel]
  )
  await execute(
    `UPDATE vehicles SET last_online_at = NOW() WHERE id = ?`,
    [vehicleId]
  )
  await execute(
    `INSERT INTO vehicle_status_logs (vehicle_id, overall_level, status_json)
     SELECT ?, ?, ?
     WHERE NOT EXISTS (
       SELECT 1
       FROM (
         SELECT overall_level, created_at
         FROM vehicle_status_logs
         WHERE vehicle_id = ?
         ORDER BY created_at DESC, id DESC
         LIMIT 1
       ) latest
       WHERE COALESCE(NULLIF(latest.overall_level, ''), 'UNKNOWN') = ?
         AND latest.created_at > NOW() - INTERVAL 5 MINUTE
     )`,
    [vehicleId, overallLevel, statusJson, vehicleId, overallLevel]
  )
}

async function syncFaultAndMessage(execute, vehicle, status, overallLevel) {
  const vehicleId = vehicle.id
  if (overallLevel === 'ERROR' || overallLevel === 'WARN') {
    const level = overallLevel === 'ERROR' ? 'danger' : 'warn'
    const title = status.overall?.text || (overallLevel === 'ERROR' ? '小车故障' : '小车告警')
    const description = buildFaultDescription(status)
    const [existingFault] = await execute(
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
    if (existingFault) {
      await execute(
        `UPDATE vehicle_faults SET updated_at = NOW() WHERE id = ?`,
        [existingFault.id]
      )
      return
    }

    const faultResult = await execute(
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
    }, execute)
    return
  }

  if (overallLevel === 'OK') {
    await resolveVehicleFaults(execute, vehicle)
  }
}

async function resolveVehicleFaults(execute, vehicle) {
  const faults = await execute(
    `SELECT id, title
     FROM vehicle_faults
     WHERE vehicle_id = ? AND status != 'resolved'`,
    [vehicle.id]
  )
  if (faults.length === 0) return

  await execute(
    `UPDATE vehicle_faults
     SET status = 'resolved', handler_user_id = NULL, resolved_at = NOW()
     WHERE vehicle_id = ? AND status != 'resolved'`,
    [vehicle.id]
  )
  for (const fault of faults) {
    await createFaultStatusMessages({
      ...fault,
      customer_id: vehicle.customer_id,
      vehicle_id: vehicle.id,
      vehicle_name: vehicle.name,
      vehicle_sn: vehicle.sn
    }, 'resolved', execute)
  }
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
