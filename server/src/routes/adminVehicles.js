import { Router } from 'express'
import { query } from '../db.js'
import { newId, newVehicleBindingCode, newVehiclePublicId } from '../utils/ids.js'
import { createPasswordHash } from '../utils/password.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { parseStatusJson } from '../utils/statusNormalizer.js'
import { isVehicleOnline } from '../utils/vehicleOnline.js'
import { invalidateVehicleStatusSubscriptions } from '../ws/statusHub.js'

const router = Router()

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

export default router
