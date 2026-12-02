import jwt from 'jsonwebtoken'
import { config } from '../config.js'
import { query } from '../db.js'
import { asyncHandler } from '../utils/asyncHandler.js'

export function signUserToken(user) {
  return jwt.sign(
    {
      sub: user.id,
      customerId: user.customer_id,
      role: user.role
    },
    config.jwtSecret,
    { expiresIn: config.jwtExpiresIn }
  )
}

export const authenticate = asyncHandler(async (req, res, next) => {
  try {
    const header = req.headers.authorization || ''
    const token = header.startsWith('Bearer ') ? header.slice(7) : ''
    if (!token) return res.status(401).json({ message: '未登录' })

    const payload = jwt.verify(token, config.jwtSecret)
    const rows = await query(
      `SELECT id, customer_id, username, role, display_name, wechat_openid, status
       FROM users
       WHERE id = ? AND status = 'active'
       LIMIT 1`,
      [payload.sub]
    )

    if (rows.length === 0) return res.status(401).json({ message: '登录已失效' })

    req.user = rows[0]
    next()
  } catch (error) {
    res.status(401).json({ message: '登录已失效' })
  }
})

export function requireAdmin(req, res, next) {
  if (req.user?.role !== 'admin') {
    return res.status(403).json({ message: '需要管理员权限' })
  }
  next()
}

export async function canAccessVehicle(user, vehicleId) {
  if (!user || !vehicleId) return false

  if (user.role === 'admin') {
    const rows = await query(
      `SELECT id FROM vehicles
       WHERE id = ? AND customer_id = ? AND status != 'disabled'
       LIMIT 1`,
      [vehicleId, user.customer_id]
    )
    return rows.length > 0
  }

  const rows = await query(
    `SELECT v.id
     FROM user_vehicles uv
     JOIN vehicles v ON v.id = uv.vehicle_id
     WHERE uv.user_id = ? AND v.id = ? AND v.customer_id = ? AND v.status != 'disabled'
     LIMIT 1`,
    [user.id, vehicleId, user.customer_id]
  )
  return rows.length > 0
}

export const requireVehicleAccess = asyncHandler(async (req, res, next) => {
  req.vehicleId = await resolveVehicleAccess(req.user, req.params.vehicleId)
  if (!req.vehicleId) return res.status(403).json({ message: '无权访问该车辆' })
  next()
})

export async function resolveVehicleAccess(user, reference) {
  if (!user || !reference) return null
  if (user.role === 'admin') return (await canAccessVehicle(user, reference)) ? reference : null

  const rows = await query(
    `SELECT v.id
     FROM user_vehicles uv
     JOIN vehicles v ON v.id = uv.vehicle_id
     WHERE uv.user_id = ? AND v.public_id = ? AND v.customer_id = ? AND v.status != 'disabled'
     LIMIT 1`,
    [user.id, reference, user.customer_id]
  )
  return rows[0]?.id || null
}
