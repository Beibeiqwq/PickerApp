import { query, withTransaction } from '../db.js'
import { httpError } from '../utils/httpError.js'
import { parseStatusJson } from '../utils/statusNormalizer.js'
import { isVehicleOnline } from '../utils/vehicleOnline.js'

export async function assignVehicleToHenhouse(user, henhouseId, vehicleRef) {
  return withTransaction(async (connection) => {
    const [henhouses] = await connection.execute(
      `SELECT id, name
       FROM henhouses
       WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [henhouseId, user.customer_id, user.id]
    )
    const henhouse = henhouses[0]
    if (!henhouse) throw httpError(404, '鸡房不存在')

    const [vehicles] = await connection.execute(
      `SELECT v.id, v.public_id, v.binding_code, v.henhouse_id, v.name, v.sn
       FROM vehicles v
       JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
       WHERE v.public_id = ?
         AND v.customer_id = ?
         AND v.status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [user.id, vehicleRef, user.customer_id]
    )
    const vehicle = vehicles[0]
    if (!vehicle) throw httpError(404, '小车不存在或不属于当前用户')
    if (vehicle.henhouse_id) throw httpError(409, '该小车已加入其他鸡房')

    await connection.execute(
      `UPDATE vehicles
       SET henhouse_id = ?
       WHERE id = ? AND customer_id = ? AND henhouse_id IS NULL`,
      [henhouse.id, vehicle.id, user.customer_id]
    )

    return {
      id: vehicle.public_id,
      bindingCode: vehicle.binding_code || '',
      name: vehicle.name,
      sn: vehicle.sn,
      henhouseId: henhouse.id,
      henhouseName: henhouse.name
    }
  })
}

export async function removeVehicleFromHenhouse(user, henhouseId, vehicleRef) {
  await withTransaction(async (connection) => {
    const [henhouses] = await connection.execute(
      `SELECT id
       FROM henhouses
       WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [henhouseId, user.customer_id, user.id]
    )
    if (!henhouses[0]) throw httpError(404, '鸡房不存在')

    const [vehicles] = await connection.execute(
      `SELECT v.id
       FROM vehicles v
       JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
       WHERE v.public_id = ?
         AND v.customer_id = ?
         AND v.henhouse_id = ?
         AND v.status != 'disabled'
       LIMIT 1
       FOR UPDATE`,
      [user.id, vehicleRef, user.customer_id, henhouseId]
    )
    const vehicle = vehicles[0]
    if (!vehicle) throw httpError(404, '小车不存在或不在当前鸡房')

    await connection.execute(
      `UPDATE vehicles
       SET henhouse_id = NULL
       WHERE id = ? AND customer_id = ? AND henhouse_id = ?`,
      [vehicle.id, user.customer_id, henhouseId]
    )
  })
}

export async function disableHenhouse(user, henhouseId) {
  return withTransaction(async (connection) => {
    const [updateResult] = await connection.execute(
      `UPDATE henhouses
       SET status = 'disabled'
       WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'`,
      [henhouseId, user.customer_id, user.id]
    )
    if (updateResult.affectedRows === 0) return updateResult

    await connection.execute(
      `UPDATE vehicles v
       JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
       SET v.henhouse_id = NULL
       WHERE v.henhouse_id = ? AND v.customer_id = ?`,
      [user.id, henhouseId, user.customer_id]
    )
    return updateResult
  })
}

export async function listHenhouses(user) {
  const rows = await query(
    `SELECT h.id, h.name, h.location, h.image_url, h.robot_count, h.remark, h.status,
            h.created_at, h.updated_at,
            COUNT(uv.vehicle_id) AS vehicle_count
     FROM henhouses h
     LEFT JOIN vehicles v ON v.henhouse_id = h.id AND v.status != 'disabled'
     LEFT JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = h.user_id
     WHERE h.customer_id = ? AND h.user_id = ? AND h.status != 'disabled'
     GROUP BY h.id
     ORDER BY h.created_at DESC`,
    [user.customer_id, user.id]
  )
  return {
    items: rows.map(toClientHenhouse),
    stats: { total: rows.length }
  }
}

export async function getHenhouse(user, henhouseId) {
  const rows = await query(
    `SELECT id, user_id, name, location, image_url, robot_count, remark, status, created_at, updated_at
     FROM henhouses
     WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'
     LIMIT 1`,
    [henhouseId, user.customer_id, user.id]
  )
  const item = rows[0]
  if (!item) throw httpError(404, '鸡房不存在')

  const vehicleRows = await query(
    `SELECT v.id, v.public_id, v.binding_code, v.henhouse_id, v.name, v.sn, v.status, v.last_online_at,
            s.overall_level, s.updated_at, s.status_json
     FROM vehicles v
     JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
     LEFT JOIN vehicle_status_latest s ON s.vehicle_id = v.id
     WHERE v.customer_id = ?
       AND v.henhouse_id = ?
       AND v.status != 'disabled'
     ORDER BY v.created_at DESC`,
    [user.id, user.customer_id, henhouseId]
  )
  const isAdmin = user.role === 'admin'
  const vehicles = vehicleRows.map((row) => toClientHenhouseVehicle(row, isAdmin))
  const data = toClientHenhouse({ ...item, vehicle_count: vehicles.length })
  return {
    data,
    vehicles,
    stats: buildVehicleStats(vehicles)
  }
}

function toClientHenhouse(row) {
  return {
    id: row.id,
    name: row.name,
    location: row.location || '',
    imageUrl: row.image_url || '',
    robotCount: Number(row.vehicle_count ?? row.robot_count ?? 0),
    remark: row.remark || '',
    status: row.status,
    createdAt: row.created_at,
    updatedAt: row.updated_at
  }
}

function toClientHenhouseVehicle(row, isAdmin) {
  const online = isVehicleOnline(row.updated_at)
  const status = online ? parseStatusJson(row.status_json, { updatedAt: row.updated_at }) : null
  return {
    id: isAdmin ? row.id : row.public_id,
    bindingCode: row.binding_code || '',
    henhouseId: row.henhouse_id || '',
    name: row.name,
    sn: row.sn,
    status: row.status,
    online,
    overallLevel: online ? (status?.overall?.level || row.overall_level || 'UNKNOWN') : 'UNKNOWN',
    batteryPercent: status?.battery?.percent ?? null,
    workProgress: normalizeWorkProgress(status?.workProgress),
    lastOnlineAt: row.last_online_at,
    updatedAt: row.updated_at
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

function buildVehicleStats(items) {
  const batteryValues = items
    .map((item) => item.batteryPercent)
    .filter((value) => typeof value === 'number' && !Number.isNaN(value))
  return {
    total: items.length,
    online: items.filter((item) => item.online).length,
    offline: items.filter((item) => !item.online).length,
    warning: items.filter((item) => item.overallLevel === 'WARN').length,
    error: items.filter((item) => item.overallLevel === 'ERROR').length,
    averageBatteryPercent: batteryValues.length
      ? Math.round((batteryValues.reduce((sum, value) => sum + value, 0) / batteryValues.length) * 10) / 10
      : null
  }
}
