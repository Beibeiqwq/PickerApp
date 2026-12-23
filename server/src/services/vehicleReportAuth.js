import { query } from '../db.js'
import { httpError } from '../utils/httpError.js'
import { verifyPasswordAsync } from '../utils/password.js'

export async function authenticateVehicleReport({ vehicleId, authKey }) {
  if (typeof vehicleId !== 'string' || !vehicleId || vehicleId.length > 64 ||
      typeof authKey !== 'string' || !authKey || authKey.length > 1024) {
    throw httpError(400, 'vehicleId、authKey 必填且长度必须有效')
  }
  const [key] = await query(
    'SELECT auth_key_hash, status FROM vehicle_auth_keys WHERE vehicle_id = ? LIMIT 1', [vehicleId]
  )
  if (key?.status !== 'active' || !(await verifyPasswordAsync(authKey, key.auth_key_hash))) {
    throw httpError(401, '车辆认证失败')
  }
  return key.auth_key_hash
}

export async function lockReportingVehicle(execute, vehicleId, authKeyHash) {
  // Serialize updates for this vehicle and recheck the credential after async verification.
  const [vehicle] = await execute(
    `SELECT v.id, v.customer_id, v.name, v.sn, v.status
     FROM vehicles v
     STRAIGHT_JOIN vehicle_auth_keys k ON k.vehicle_id = v.id
     WHERE v.id = ? AND k.status = 'active' AND k.auth_key_hash = ?
     FOR UPDATE`,
    [vehicleId, authKeyHash]
  )
  if (!vehicle) throw httpError(401, '车辆认证失败')
  return vehicle
}
