import { query, withTransaction } from '../db.js'
import { canAccessVehicle } from '../middleware/auth.js'
import { httpError } from '../utils/httpError.js'
import { createFaultStatusMessages } from './automaticMessageService.js'
import { createConnectionExecutor, createFaultSupportRequestMessages, hasFaultSupportRequest } from './messageService.js'

export async function requestFaultSupport(user, faultId) {
  const rows = await query(
    `SELECT f.id, f.vehicle_id, f.title, f.description, f.status,
            v.name AS vehicle_name, v.sn AS vehicle_sn
     FROM vehicle_faults f
     JOIN vehicles v ON v.id = f.vehicle_id
     WHERE f.id = ? AND f.customer_id = ?
     LIMIT 1`,
    [faultId, user.customer_id]
  )
  const fault = rows[0]
  if (!fault) throw httpError(404, '故障记录不存在')
  if (!(await canAccessVehicle(user, fault.vehicle_id))) {
    throw httpError(403, '无权处理该车辆故障')
  }
  if (fault.status === 'resolved') {
    throw httpError(400, '故障已解决，无需联系客服')
  }
  if (await hasFaultSupportRequest(fault.id, user.id)) {
    return null
  }

  const adminRows = await query(
    `SELECT COUNT(*) AS count
     FROM users
     WHERE customer_id = ? AND role = 'admin' AND status = 'active'`,
    [user.customer_id]
  )
  if (Number(adminRows[0]?.count || 0) === 0) {
    throw httpError(503, '当前暂无可联系的管理员')
  }

  const senderName = user.display_name || user.username || '用户'
  const supportTitle = `${senderName}请求处理故障`.slice(0, 120)
  const supportContent = `${fault.vehicle_name || fault.vehicle_sn}：${fault.title}${fault.description ? `，${fault.description}` : ''}`.slice(0, 500)
  const result = await createFaultSupportRequestMessages({
    customerId: user.customer_id,
    senderUserId: user.id,
    vehicleId: fault.vehicle_id,
    faultId: fault.id,
    title: supportTitle,
    content: supportContent
  })

  return Number(result.affectedRows || 0)
}

export async function updateFaultStatus(user, faultId, status) {
  return withTransaction(async (connection) => {
    const [vehicles] = await connection.execute(
      `SELECT id, name AS vehicle_name, sn AS vehicle_sn
       FROM vehicles
       WHERE id = (SELECT vehicle_id FROM vehicle_faults WHERE id = ? AND customer_id = ?)
       FOR UPDATE`,
      [faultId, user.customer_id]
    )
    const vehicle = vehicles[0]
    if (!vehicle) throw httpError(404, '故障记录不存在')

    const [rows] = await connection.execute(
      `SELECT id, customer_id, vehicle_id, title, status
       FROM vehicle_faults
       WHERE id = ? AND customer_id = ?
       LIMIT 1 FOR UPDATE`,
      [faultId, user.customer_id]
    )
    const fault = rows[0]
    if (!fault) throw httpError(404, '故障记录不存在')
    if (fault.status === 'resolved' && status === 'processing') {
      throw httpError(409, '已解决故障不能重新开始处理')
    }

    if (fault.status !== status) {
      await connection.execute(
        `UPDATE vehicle_faults
         SET status = ?, handler_user_id = ?,
             resolved_at = CASE WHEN ? = 'resolved' THEN NOW() ELSE NULL END
         WHERE id = ? AND customer_id = ?`,
        [status, user.id, status, faultId, user.customer_id]
      )
    }
    await createFaultStatusMessages(
      { ...fault, vehicle_name: vehicle.vehicle_name, vehicle_sn: vehicle.vehicle_sn },
      status,
      createConnectionExecutor(connection)
    )
    const [updatedRows] = await connection.execute(
      `SELECT status, resolved_at, updated_at
       FROM vehicle_faults
       WHERE id = ? AND customer_id = ?
       LIMIT 1 FOR UPDATE`,
      [faultId, user.customer_id]
    )
    return updatedRows[0]
  })
}

export async function listFaults(user, vehicleId) {
  const params = [user.customer_id]
  let filterSql = ''
  if (vehicleId) {
    filterSql = ' AND f.vehicle_id = ?'
    params.push(vehicleId)
  }
  if (user.role !== 'admin') {
    filterSql += ' AND EXISTS (SELECT 1 FROM user_vehicles uv WHERE uv.vehicle_id = f.vehicle_id AND uv.user_id = ?)'
    params.push(user.id)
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
  return rows.map((row) => toClientFault(row, user.role === 'admin'))
}

export async function getFault(user, faultId) {
  const rows = await query(
    `SELECT f.id, f.vehicle_id, f.level, f.title, f.description, f.status,
            f.resolved_at, f.created_at, f.updated_at,
            v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn
     FROM vehicle_faults f
     JOIN vehicles v ON v.id = f.vehicle_id
     WHERE f.id = ? AND f.customer_id = ?
     LIMIT 1`,
    [faultId, user.customer_id]
  )
  const item = rows[0]
  if (!item) throw httpError(404, '故障记录不存在')
  if (!(await canAccessVehicle(user, item.vehicle_id))) {
    throw httpError(403, '无权访问该车辆')
  }
  const supportRequested = user.role === 'user'
    ? await hasFaultSupportRequest(item.id, user.id)
    : false
  return { ...toClientFault(item, user.role === 'admin'), supportRequested }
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
