import { Router } from 'express'
import { asyncHandler } from '../utils/asyncHandler.js'
import { resolveVehicleAccess } from '../middleware/auth.js'
import { getFault, listFaults, requestFaultSupport, updateFaultStatus } from '../services/faultService.js'

const router = Router()

const adminRouter = Router()

router.get('/faults', asyncHandler(async (req, res) => {
  const vehicleRef = String(req.query.vehicleId || '').trim()
  const vehicleId = vehicleRef ? await resolveVehicleAccess(req.user, vehicleRef) : ''
  if (vehicleRef && !vehicleId) {
    return res.status(403).json({ message: '无权访问该车辆' })
  }

  const items = await listFaults(req.user, vehicleId)
  res.json({ items })
}))

router.get('/faults/:id', asyncHandler(async (req, res) => {
  const data = await getFault(req.user, req.params.id)
  res.json({ data })
}))

router.post('/faults/:id/support-request', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(403).json({ message: '仅普通用户可以提交故障求助' })
  }

  const recipientCount = await requestFaultSupport(req.user, req.params.id)
  res.status(recipientCount === null ? 200 : 201).json({
    success: true,
    alreadyRequested: !recipientCount,
    recipientCount: recipientCount ?? 0
  })
}))

adminRouter.put('/faults/:faultId/status', asyncHandler(async (req, res) => {
  const status = String(req.body?.status || '').trim()
  if (!['processing', 'resolved'].includes(status)) {
    return res.status(400).json({ message: '故障处理状态不合法' })
  }

  const updated = await updateFaultStatus(req.user, req.params.faultId, status)
  res.json({
    success: true,
    data: {
      id: req.params.faultId,
      status: updated.status,
      resolvedAt: updated.resolved_at,
      updatedAt: updated.updated_at
    }
  })
}))

export { adminRouter as adminFaultRouter }

export default router
