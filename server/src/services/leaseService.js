import { query } from '../db.js'
import { runBillingForUser } from './billingService.js'
import { httpError } from '../utils/httpError.js'
import { publishVehicleStatusSnapshots } from '../ws/statusHub.js'

export async function updateAssignedVehicleLease({ userId, vehicleId, customerId, value }) {
  const leaseExpiresAt = normalizeLeaseExpiresAt(value)
  const result = await query(
    `UPDATE user_vehicles uv
     JOIN vehicles v ON v.id = uv.vehicle_id
     JOIN users u ON u.id = uv.user_id AND u.customer_id = v.customer_id
     SET uv.lease_expires_at = ?
     WHERE uv.user_id = ? AND uv.vehicle_id = ? AND v.customer_id = ?
       AND v.status != 'disabled' AND u.role = 'user' AND u.status = 'active'`,
    [leaseExpiresAt, userId, vehicleId, customerId]
  )
  if (!result.affectedRows) throw httpError(404, '绑定关系不存在')
  const { vehicleIds, ...billingResult } = await runBillingForUser(userId, customerId)
  await publishVehicleStatusSnapshots(vehicleIds)
  return { success: true, leaseExpiresAt, billingResult }
}

export function normalizeLeaseExpiresAt(value) {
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
