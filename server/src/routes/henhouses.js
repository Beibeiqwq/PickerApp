import { Router } from 'express'
import { asyncHandler } from '../utils/asyncHandler.js'
import { query } from '../db.js'
import { newId } from '../utils/ids.js'
import {
  assignVehicleToHenhouse,
  disableHenhouse,
  getHenhouse,
  listHenhouses,
  removeVehicleFromHenhouse
} from '../services/henhouseService.js'

const router = Router()

router.get('/henhouses', asyncHandler(async (req, res) => {
  res.json(await listHenhouses(req.user))
}))

router.post('/henhouses', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  const name = String(req.body?.name || '').trim()
  const location = String(req.body?.location || '').trim()
  const imageUrl = String(req.body?.imageUrl || '').trim()
  const remark = String(req.body?.remark || '').trim()
  if (!name) return res.status(400).json({ message: '鸡房名称必填' })

  const id = newId()
  await query(
    `INSERT INTO henhouses (id, customer_id, user_id, name, location, image_url, remark)
     VALUES (?, ?, ?, ?, ?, ?, ?)`,
    [id, req.user.customer_id, req.user.id, name, location, imageUrl, remark]
  )
  res.status(201).json({ id })
}))

router.post('/henhouses/:id/vehicles', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  const vehicleRef = String(req.body?.vehicleId || '').trim()
  if (!vehicleRef) return res.status(400).json({ message: '请选择小车' })

  const result = await assignVehicleToHenhouse(req.user, req.params.id, vehicleRef)

  res.json({ success: true, vehicle: result })
}))

router.delete('/henhouses/:id/vehicles/:vehicleId', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  await removeVehicleFromHenhouse(req.user, req.params.id, req.params.vehicleId)

  res.json({ success: true })
}))

router.get('/henhouses/:id', asyncHandler(async (req, res) => {
  res.json(await getHenhouse(req.user, req.params.id))
}))

router.put('/henhouses/:id', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  const name = String(req.body?.name || '').trim()
  const location = String(req.body?.location || '').trim()
  const imageUrl = String(req.body?.imageUrl || '').trim()
  const remark = String(req.body?.remark || '').trim()
  if (!name) return res.status(400).json({ message: '鸡房名称必填' })

  const result = await query(
    `UPDATE henhouses
     SET name = ?, location = ?, image_url = ?, remark = ?
     WHERE id = ? AND customer_id = ? AND user_id = ? AND status != 'disabled'`,
    [name, location, imageUrl, remark, req.params.id, req.user.customer_id, req.user.id]
  )
  if (result.affectedRows === 0) return res.status(404).json({ message: '鸡房不存在' })
  res.json({ success: true })
}))

router.delete('/henhouses/:id', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不参与鸡房管理' })
  }

  const result = await disableHenhouse(req.user, req.params.id)
  if (result.affectedRows === 0) return res.status(404).json({ message: '鸡房不存在' })
  res.json({ success: true })
}))

export default router
