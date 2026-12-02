import { randomInt } from 'node:crypto'
import { Router } from 'express'
import { authenticate } from '../middleware/auth.js'
import { query, withTransaction } from '../db.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { httpError } from '../utils/httpError.js'
import { buildBillingSource, fetchOverdueItemsForUser, settleOverdueForUser } from '../services/billingService.js'
import { nextOrderNo, ORDER_PREFIX } from '../services/orderService.js'
import { publishVehicleStatusSnapshots } from '../ws/statusHub.js'

const router = Router()
const PHONE_CODE_TTL_MS = 5 * 60 * 1000
const PAYMENT_METHODS = new Set(['wechat', 'alipay', 'bank'])
const TRANSACTION_TYPES = new Set(['recharge', 'deduct', 'adjust'])
const PAYMENT_METHOD_LABELS = {
  wechat: '微信支付',
  alipay: '支付宝',
  bank: '银行卡'
}
const RECHARGE_BONUS_CENTS = new Map([
  [10000, 500],
  [30000, 2000],
  [50000, 4000],
  [100000, 10000]
])
const phoneVerifyCodes = new Map()

router.use(authenticate)

router.get('/profile', asyncHandler(async (req, res) => {
  const user = await loadActiveUserProfile(req.user.id)
  if (!user) return res.status(401).json({ message: '登录已失效' })

  res.json({ data: toClientProfile(user) })
}))

router.post('/phone-code', asyncHandler(async (req, res) => {
  const phone = String(req.body?.phone || '').trim()
  if (!phone) return res.status(400).json({ message: '手机号必填' })

  const user = await loadActiveUserProfile(req.user.id)
  if (!user) return res.status(401).json({ message: '登录已失效' })
  if (phone === (user.phone || '')) {
    return res.status(400).json({ message: '手机号未变化' })
  }

  const existing = await query(
    `SELECT id FROM users WHERE (username = ? OR phone = ?) AND id != ? LIMIT 1`,
    [phone, phone, req.user.id]
  )
  if (existing.length > 0) {
    return res.status(409).json({ message: '手机号已被占用' })
  }

  const code = String(randomInt(0, 1000000)).padStart(6, '0')
  phoneVerifyCodes.set(phoneCodeKey(req.user.id, phone), {
    code,
    expiresAt: Date.now() + PHONE_CODE_TTL_MS
  })

  res.json({
    message: '验证码已生成',
    debugCode: code,
    expiresInSeconds: Math.floor(PHONE_CODE_TTL_MS / 1000)
  })
}))

router.put('/profile', asyncHandler(async (req, res) => {
  const forbiddenFields = ['id', 'customerId', 'role', 'balanceCents', 'username']
  const forbiddenField = forbiddenFields.find((field) => req.body?.[field] !== undefined)
  if (forbiddenField) {
    return res.status(400).json({ message: '不允许修改用户ID、登录账号、角色或余额信息' })
  }

  const displayName = String(req.body?.displayName || '').trim()
  const phone = String(req.body?.phone || '').trim()
  const email = String(req.body?.email || '').trim()
  const phoneCode = String(req.body?.phoneCode || '').trim()

  if (!displayName || !phone) {
    return res.status(400).json({ message: '昵称和手机号必填' })
  }

  const currentUser = await loadActiveUserProfile(req.user.id)
  if (!currentUser) return res.status(401).json({ message: '登录已失效' })
  const phoneChanged = phone !== (currentUser.phone || '')

  const existing = await query(
    `SELECT id FROM users WHERE (username = ? OR phone = ?) AND id != ? LIMIT 1`,
    [phone, phone, req.user.id]
  )
  if (existing.length > 0) {
    return res.status(409).json({ message: '手机号已被占用' })
  }

  if (phoneChanged && !consumePhoneCode(req.user.id, phone, phoneCode)) {
    return res.status(400).json({ message: '验证码错误或已过期' })
  }

  await query(
    `UPDATE users
     SET username = ?, display_name = ?, phone = ?, email = ?
     WHERE id = ? AND status = 'active'`,
    [phone, displayName, phone, email, req.user.id]
  )

  const user = await loadActiveUserProfile(req.user.id)
  res.json({ data: toClientProfile(user) })
}))

function phoneCodeKey(userId, phone) {
  return `${userId}:${phone}`
}

function consumePhoneCode(userId, phone, code) {
  const key = phoneCodeKey(userId, phone)
  const record = phoneVerifyCodes.get(key)
  phoneVerifyCodes.delete(key)
  return Boolean(record && record.expiresAt >= Date.now() && record.code === code)
}

async function loadActiveUserProfile(userId) {
  const rows = await query(
    `SELECT id, customer_id, username, role, display_name, phone, email, avatar_url, balance_cents
     FROM users
     WHERE id = ? AND status = 'active'
     LIMIT 1`,
    [userId]
  )
  return rows[0] || null
}

function toClientProfile(user) {
  return {
    id: user.id,
    customerId: user.customer_id,
    username: user.username,
    role: user.role,
    displayName: user.display_name || user.username,
    phone: user.phone || '',
    email: user.email || '',
    avatarUrl: user.avatar_url || '',
    balanceCents: user.balance_cents || 0
  }
}

router.get('/transactions', asyncHandler(async (req, res) => {
  const isAdmin = req.user.role === 'admin'
  const limit = normalizeLimit(req.query.limit)
  const offset = normalizeOffset(req.query.offset)
  const type = String(req.query.type || '').trim()
  if (type && !TRANSACTION_TYPES.has(type)) {
    return res.status(400).json({ message: '交易类型不合法' })
  }
  const params = [req.user.id, req.user.customer_id]
  const typeFilterSql = type ? ' AND t.type = ?' : ''
  if (type) params.push(type)
  const rows = await query(
    `SELECT t.id, t.order_no AS transaction_order_no, t.type, t.title, t.amount_cents, t.balance_after_cents,
            t.remark, t.created_at,
            r.vehicle_id AS source_vehicle_id,
            v.public_id AS source_vehicle_public_id,
            r.mode AS source_mode,
            r.period_key AS source_period_key,
            r.order_no AS source_order_no,
            r.amount_cents AS source_amount_cents,
            r.status AS source_status,
            v.name AS source_vehicle_name,
            v.sn AS source_vehicle_sn
     FROM account_transactions t
     LEFT JOIN vehicle_billing_records r
       ON r.customer_id = t.customer_id
      AND r.user_id = t.user_id
      AND (
        t.remark = CONCAT('vehicle ', r.vehicle_id, ' ', r.mode, ' ', r.period_key)
        OR t.remark = CONCAT('vehicle ', r.vehicle_id, ' ', r.period_key)
      )
     LEFT JOIN vehicles v ON v.id = r.vehicle_id
     WHERE t.user_id = ? AND t.customer_id = ?${typeFilterSql}
     ORDER BY t.created_at DESC
     LIMIT ${limit + 1} OFFSET ${offset}`,
    params
  )
  const items = rows.slice(0, limit)

  res.json({
    items: items.map((row) => ({
      id: row.id,
      type: row.type,
      title: row.title,
      amountCents: row.amount_cents,
      balanceAfterCents: row.balance_after_cents,
      remark: !isAdmin && /^(vehicle|deposit|deposit_refund) /i.test(row.remark || '') ? '' : row.remark,
      orderNo: row.transaction_order_no || row.source_order_no || '',
      source: buildBillingSource({
        vehicle_id: isAdmin ? row.source_vehicle_id : row.source_vehicle_public_id,
        vehicle_name: row.source_vehicle_name,
        vehicle_sn: row.source_vehicle_sn,
        mode: row.source_mode,
        period_key: row.source_period_key,
        order_no: row.source_order_no,
        amount_cents: row.source_amount_cents,
        status: row.source_status
      }),
      createdAt: row.created_at
    })),
    page: {
      limit,
      offset,
      hasMore: rows.length > limit
    }
  })
}))

router.post('/recharge', asyncHandler(async (req, res) => {
  const amountCents = Number(req.body?.amountCents || 0)
  const paymentMethod = String(req.body?.paymentMethod || 'wechat').trim()
  if (!Number.isInteger(amountCents) || amountCents <= 0) {
    return res.status(400).json({ message: '充值金额不合法' })
  }
  if (!PAYMENT_METHODS.has(paymentMethod)) {
    return res.status(400).json({ message: '支付方式不合法' })
  }

  const bonusCents = RECHARGE_BONUS_CENTS.get(amountCents) || 0
  const creditCents = amountCents + bonusCents
  const mockOrderNo = `MOCK${Date.now()}${randomInt(100000, 999999)}`
  let orderNo = ''

  await withTransaction(async (connection) => {
    const [users] = await connection.execute(
      `SELECT balance_cents
       FROM users
       WHERE id = ? AND customer_id = ? AND status = 'active'
       LIMIT 1 FOR UPDATE`,
      [req.user.id, req.user.customer_id]
    )
    const user = users[0]
    if (!user) throw httpError(401, '登录已失效')

    const nextBalance = Number(user.balance_cents || 0) + creditCents
    orderNo = await nextOrderNo(connection, ORDER_PREFIX.recharge)
    await connection.execute(
      `UPDATE users SET balance_cents = ? WHERE id = ? AND customer_id = ?`,
      [nextBalance, req.user.id, req.user.customer_id]
    )
    await connection.execute(
      `INSERT INTO account_transactions
       (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
       VALUES (?, ?, ?, 'recharge', '账户充值', ?, ?, ?)`,
      [
        req.user.customer_id,
        req.user.id,
        orderNo,
        creditCents,
        nextBalance,
        `模拟${PAYMENT_METHOD_LABELS[paymentMethod]}充值，实付 ${amountCents} 分，赠送 ${bonusCents} 分，订单 ${mockOrderNo}`
      ]
    )
  })

  const settleResult = await settleOverdueForUser(req.user.id, req.user.customer_id)
  await publishVehicleStatusSnapshots(settleResult.vehicleIds)

  const rows = await query(
    `SELECT balance_cents FROM users WHERE id = ? AND customer_id = ? LIMIT 1`,
    [req.user.id, req.user.customer_id]
  )
  res.json({
    success: true,
    data: {
      balanceCents: Number(rows[0]?.balance_cents || 0),
      settled: settleResult.settled,
      amountCents,
      bonusCents,
      creditCents,
      paymentMethod,
      paymentMethodText: PAYMENT_METHOD_LABELS[paymentMethod],
      orderNo,
      settledOrderNos: settleResult.orderNos || [],
      mockOrderNo
    }
  })
}))

function normalizeLimit(value) {
  const limit = Number.parseInt(value, 10)
  if (!Number.isFinite(limit) || limit <= 0) return 50
  return Math.min(limit, 50)
}

function normalizeOffset(value) {
  const offset = Number.parseInt(value, 10)
  if (!Number.isFinite(offset) || offset < 0) return 0
  return offset
}

router.get('/billing', asyncHandler(async (req, res) => {
  const overdueItems = await fetchOverdueItemsForUser(req.user.id, req.user.customer_id, req.user.role === 'admin')
  const totalOverdueCents = overdueItems.reduce((sum, item) => sum + Number(item.amountCents || 0), 0)

  res.json({
    data: {
      enabled: true,
      mode: 'internal',
      description: '内部余额扣费',
      unitPriceCents: 0,
      overdueItems,
      overdueCount: overdueItems.length,
      totalOverdueCents
    }
  })
}))

export default router
