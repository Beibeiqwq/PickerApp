import { Router } from 'express'
import { asyncHandler } from '../utils/asyncHandler.js'
import { resolveVehicleAccess } from '../middleware/auth.js'
import {
  MESSAGE_TYPES,
  fetchMessagesForUser,
  markAllMessagesReadForUser,
  markMessageReadForUser
} from '../services/messageService.js'

const router = Router()

router.get('/messages', asyncHandler(async (req, res) => {
  const vehicleRef = String(req.query.vehicleId || '').trim()
  const vehicleId = vehicleRef ? await resolveVehicleAccess(req.user, vehicleRef) : ''
  if (vehicleRef && !vehicleId) {
    return res.status(403).json({ message: '无权访问该车辆' })
  }

  const type = String(req.query.type || '').trim()
  const vehicleQuery = String(req.query.vehicleQuery || '').trim().slice(0, 120)
  const before = String(req.query.before || '').trim()
  const limit = Math.min(50, Math.max(1, Math.trunc(Number(req.query.limit)) || 50))
  if ((type && !MESSAGE_TYPES.includes(type)) || (before && !/^[1-9]\d{0,19}$/.test(before))) {
    return res.status(400).json({ message: '消息筛选参数不合法' })
  }

  const rows = await fetchMessagesForUser({
    customerId: req.user.customer_id,
    userId: req.user.id,
    vehicleId,
    type,
    vehicleQuery,
    userFacing: req.user.role !== 'admin',
    before,
    limit
  })
  const items = rows.slice(0, limit)
  res.json({
    items: items.map((row) => toClientMessage(row, req.user.role === 'admin')),
    nextCursor: rows.length > limit ? String(items[items.length - 1].id) : ''
  })
}))

router.post('/messages/read-all', asyncHandler(async (req, res) => {
  const result = await markAllMessagesReadForUser({
    customerId: req.user.customer_id,
    userId: req.user.id
  })
  res.json({ success: true, updatedCount: result.affectedRows })
}))

router.post('/messages/:id/read', asyncHandler(async (req, res) => {
  const result = await markMessageReadForUser(req.params.id, {
    customerId: req.user.customer_id,
    userId: req.user.id
  })
  if (result.affectedRows === 0) return res.status(404).json({ message: '消息不存在' })
  res.json({ success: true })
}))

function toClientMessage(row, isAdmin) {
  return {
    id: row.id,
    type: row.message_type || 'vehicle_alert',
    eventType: row.event_type || '',
    eventKey: isAdmin ? (row.event_key || '') : '',
    faultId: row.fault_id || '',
    senderUserId: row.sender_user_id || '',
    senderName: row.sender_display_name || row.sender_username || '',
    vehicleId: (isAdmin ? row.vehicle_id : row.public_id) || '',
    vehicleName: row.vehicle_name || '',
    vehicleSn: row.vehicle_sn || '',
    level: row.level,
    title: row.title,
    content: row.content || '',
    read: Boolean(row.read_at),
    readAt: row.read_at,
    createdAt: row.created_at
  }
}

export default router
