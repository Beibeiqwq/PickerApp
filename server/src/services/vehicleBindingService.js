import { httpError } from '../utils/httpError.js'

async function lockBindingUser(connection, customerId, userId) {
  const [users] = await connection.execute(
    `SELECT id, role, status FROM users WHERE id = ? AND customer_id = ? LIMIT 1 FOR UPDATE`,
    [userId, customerId]
  )
  if (!users.length) throw httpError(404, '用户不存在或无权管理')
  if (users[0].role !== 'user' || users[0].status !== 'active') {
    throw httpError(400, '只能为启用的普通用户绑定车辆')
  }
}

export async function bindUserVehicleByCode(connection, customerId, { userId, bindingCode }) {
  await lockBindingUser(connection, customerId, userId)
  const [vehicles] = await connection.execute(
    `SELECT id FROM vehicles WHERE binding_code = ? AND customer_id = ? AND status = 'active' LIMIT 1 FOR UPDATE`,
    [bindingCode, customerId]
  )
  if (!vehicles.length) throw httpError(404, '绑定码无效或已失效')
  const vehicleId = vehicles[0].id
  await releaseInactiveVehicleBindings(connection, customerId, [vehicleId])
  const [bindings] = await connection.execute(
    `SELECT user_id FROM user_vehicles WHERE vehicle_id = ? FOR UPDATE`,
    [vehicleId]
  )
  if (bindings.length) {
    if (bindings[0].user_id !== userId) throw httpError(409, '该车辆已被其他用户绑定')
    return vehicleId
  }
  await connection.execute(`INSERT INTO user_vehicles (user_id, vehicle_id) VALUES (?, ?)`, [userId, vehicleId])
  return vehicleId
}

export async function unbindUserVehicle(connection, customerId, { userId, vehicleId }) {
  await lockBindingUser(connection, customerId, userId)
  await connection.execute(
    `UPDATE vehicles v
     JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
     JOIN henhouses h ON h.id = v.henhouse_id AND h.user_id = uv.user_id AND h.customer_id = ?
     SET v.henhouse_id = NULL WHERE v.customer_id = ? AND v.id = ?`,
    [userId, customerId, customerId, vehicleId]
  )
  const [result] = await connection.execute(
    `DELETE uv FROM user_vehicles uv JOIN vehicles v ON v.id = uv.vehicle_id
     WHERE uv.user_id = ? AND uv.vehicle_id = ? AND v.customer_id = ?`,
    [userId, vehicleId, customerId]
  )
  if (!result.affectedRows) throw httpError(404, '该用户未绑定此车辆')
}

export async function replaceUserVehicles(connection, customerId, userId, vehicleIds) {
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

export async function releaseBindingsIfUserInactive(connection, customerId, userId) {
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

export async function clearUserHenhouseAssignments(connection, customerId, userId, keepVehicleIds = []) {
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
