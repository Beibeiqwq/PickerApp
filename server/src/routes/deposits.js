import { Router } from 'express'
import { asyncHandler } from '../utils/asyncHandler.js'
import { resolveVehicleAccess } from '../middleware/auth.js'
import { runBillingForUser } from '../services/billingService.js'
import {
  configureVehicleDeposit,
  payVehicleDeposit,
  requestVehicleDepositRefund,
  reviewDepositRefund
} from '../services/depositService.js'
import { listAdminDeposits, listDepositRefunds, listUserDeposits } from '../services/depositQueries.js'
import { publishVehicleStatusSnapshots } from '../ws/statusHub.js'

const router = Router()

const adminRouter = Router()

router.get('/deposits', asyncHandler(async (req, res) => {
  const vehicleRef = String(req.query.vehicleId || '').trim()
  const vehicleId = vehicleRef ? await resolveVehicleAccess(req.user, vehicleRef) : ''
  if (vehicleRef && !vehicleId) {
    return res.status(403).json({ message: '无权访问该车辆' })
  }

  const items = await listUserDeposits(req.user, vehicleId)
  res.json({ items })
}))

router.post('/deposits/:vehicleId/pay', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员无需缴纳押金' })
  }

  const result = await payVehicleDeposit(req.user, req.params.vehicleId)
  const { vehicleId, ...data } = result
  const { vehicleIds, ...billingResult } = await runBillingForUser(req.user.id, req.user.customer_id)
  await publishVehicleStatusSnapshots([vehicleId, ...vehicleIds])

  res.json({ success: true, data: { ...data, billingResult } })
}))

router.post('/deposits/:vehicleId/refund-request', asyncHandler(async (req, res) => {
  if (req.user.role !== 'user') {
    return res.status(400).json({ message: '管理员不能发起押金退还申请' })
  }

  const result = await requestVehicleDepositRefund(req.user, req.params.vehicleId)

  res.status(201).json({ success: true, data: result })
}))

adminRouter.get('/deposits', asyncHandler(async (req, res) => {
  const keyword = String(req.query.q || '').trim()
  const status = String(req.query.status || '').trim()
  if (status && !['paid', 'unpaid', 'refunded', 'waived', 'refund_pending'].includes(status)) {
    return res.status(400).json({ message: '押金状态不合法' })
  }

  const result = await listAdminDeposits(req.user.customer_id, keyword, status)
  res.json(result)
}))

adminRouter.get('/deposit-refunds', asyncHandler(async (req, res) => {
  const status = String(req.query.status || '').trim()
  const requestId = String(req.query.requestId || '').trim()
  if (status && !['pending', 'approved', 'rejected'].includes(status)) {
    return res.status(400).json({ message: '审核状态不合法' })
  }
  if (requestId && !/^\d+$/.test(requestId)) {
    return res.status(400).json({ message: '申请编号不合法' })
  }

  const items = await listDepositRefunds(req.user.customer_id, status, requestId)
  res.json({ items })
}))

adminRouter.put('/deposit-refunds/:requestId/review', asyncHandler(async (req, res) => {
  const action = String(req.body?.action || '').trim()
  const reviewRemark = String(req.body?.remark || '').trim().slice(0, 255)
  if (!['approved', 'rejected'].includes(action)) {
    return res.status(400).json({ message: '审核操作不合法' })
  }

  const result = await reviewDepositRefund(req.user, req.params.requestId, action, reviewRemark)

  if (result.status === 'approved') {
    await publishVehicleStatusSnapshots([result.vehicleId])
  }
  res.json({ success: true, data: result })
}))

adminRouter.post('/vehicles/:vehicleId/deposit', asyncHandler(async (req, res) => {
  const amountCents = Number(req.body?.amountCents || 0)
  const remark = String(req.body?.remark || '').trim().slice(0, 255)
  if (!Number.isInteger(amountCents) || amountCents < 0) {
    return res.status(400).json({ message: '押金金额不合法' })
  }

  await configureVehicleDeposit(req.user.customer_id, req.params.vehicleId, amountCents, remark)

  res.json({ success: true })
}))

export { adminRouter as adminDepositRouter }

export default router
