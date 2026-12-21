import { Router } from 'express'
import { asyncHandler } from '../utils/asyncHandler.js'
import {
  clearOverdueForUser,
  formatMoney,
  reconcileUserBilling,
  saveVehicleBillingSettings,
  adjustUserBalance,
  setUserBalance
} from '../services/billingService.js'
import { publishVehicleStatusSnapshots } from '../ws/statusHub.js'

const router = Router()

router.post('/users/:userId/balance', asyncHandler(async (req, res) => {
  const { balanceCents = 0 } = req.body || {}
  const nextBalance = Number(balanceCents)
  if (!Number.isInteger(nextBalance) || nextBalance < 0) {
    return res.status(400).json({ message: '余额金额不合法' })
  }

  const orderNo = await setUserBalance(req.user, req.params.userId, nextBalance)

  const { vehicleIds, result } = await reconcileUserBilling(req.params.userId, req.user.customer_id)
  await publishVehicleStatusSnapshots(vehicleIds)

  res.json({
    success: true,
    orderNo,
    billingResult: result
  })
}))

router.post('/users/:userId/balance/recharge', asyncHandler(async (req, res) => {
  const amountCents = Number(req.body?.amountCents)
  if (!Number.isInteger(amountCents) || amountCents <= 0) return res.status(400).json({ message: '充值金额不合法' })
  const orderNo = await adjustUserBalance(req.user, req.params.userId, amountCents, 'recharge')
  const { vehicleIds, result } = await reconcileUserBilling(req.params.userId, req.user.customer_id)
  await publishVehicleStatusSnapshots(vehicleIds)
  res.json({ success: true, orderNo, billingResult: result })
}))

router.post('/users/:userId/balance/deduct', asyncHandler(async (req, res) => {
  const amountCents = Number(req.body?.amountCents)
  if (!Number.isInteger(amountCents) || amountCents <= 0) return res.status(400).json({ message: '扣费金额不合法' })
  const orderNo = await adjustUserBalance(req.user, req.params.userId, amountCents, 'deduct')
  const { vehicleIds, result } = await reconcileUserBilling(req.params.userId, req.user.customer_id)
  await publishVehicleStatusSnapshots(vehicleIds)
  res.json({ success: true, orderNo, billingResult: result })
}))

router.post('/users/:userId/overdue/clear', asyncHandler(async (req, res) => {
  const result = await clearOverdueForUser(req.params.userId, req.user.customer_id, req.user.username)
  await publishVehicleStatusSnapshots(result.vehicleIds)
  res.json({
    success: true,
    clearResult: {
      ...result,
      message: result.cleared > 0
        ? `已清空 ${result.cleared} 笔欠费，合计 ¥${formatMoney(result.clearedCents)}`
        : '当前没有欠费'
    }
  })
}))

router.post('/vehicles/:vehicleId/billing', asyncHandler(async (req, res) => {
  const { amountCents = 0, enabled = true } = req.body || {}
  const amount = Number(amountCents)
  if (!Number.isInteger(amount) || amount < 0) {
    return res.status(400).json({ message: '扣费金额不合法' })
  }

  await saveVehicleBillingSettings(req.user.customer_id, req.params.vehicleId, amount, enabled)

  res.json({ success: true })
}))

export default router
