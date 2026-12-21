import { Router } from 'express'
import { authenticate, requireAdmin } from '../middleware/auth.js'
import { query, withTransaction } from '../db.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import {
  isFeatureEnabled, loadCustomerFeatures, loadDefaultCustomerId, updateCustomerFeature
} from '../services/featureService.js'
import { buildBillingSource } from '../services/billingService.js'
import { createAnnouncementMessages } from '../services/messageService.js'
import adminBillingRouter from './adminBilling.js'
import adminUsersRouter from './adminUsers.js'
import adminVehiclesRouter from './adminVehicles.js'
import { adminDepositRouter } from './deposits.js'
import { adminFaultRouter } from './faults.js'
import { createTransactionBackup } from '../services/transactionBackupService.js'

const router = Router()

router.use(authenticate, requireAdmin)
router.use(adminBillingRouter, adminDepositRouter, adminFaultRouter, adminUsersRouter, adminVehiclesRouter)

router.get('/features', asyncHandler(async (req, res) => {
  const customerId = req.user.customer_id
  const [features, defaultCustomerId] = await Promise.all([
    loadCustomerFeatures(customerId),
    loadDefaultCustomerId()
  ])
  const canManagePublicRegistration = customerId === defaultCustomerId
  if (!canManagePublicRegistration) {
    features.publicRegistration = await isFeatureEnabled(defaultCustomerId, 'publicRegistration')
  }
  res.set('Cache-Control', 'no-store').json({ data: { features, canManagePublicRegistration } })
}))

router.put('/features/:key', asyncHandler(async (req, res) => {
  const { enabled } = req.body || {}
  await updateCustomerFeature(req.user.customer_id, req.params.key, enabled)
  res.json({ data: { enabled } })
}))

router.post('/announcements', asyncHandler(async (req, res) => {
  const title = String(req.body?.title || '').trim()
  const content = String(req.body?.content || '').trim()
  if (!title || !content) {
    return res.status(400).json({ message: '公告标题和内容必填' })
  }
  if (title.length > 120) {
    return res.status(400).json({ message: '公告标题不能超过 120 个字符' })
  }
  if (content.length > 500) {
    return res.status(400).json({ message: '公告内容不能超过 500 个字符' })
  }

  const result = await createAnnouncementMessages({
    customerId: req.user.customer_id,
    senderUserId: req.user.id,
    title,
    content
  })
  res.status(201).json({
    success: true,
    recipientCount: Number(result.affectedRows || 0)
  })
}))

router.get('/dashboard', asyncHandler(async (req, res) => {
  const customerId = req.user.customer_id
  const [summary] = await query(
    `SELECT
       (SELECT COUNT(*) FROM users WHERE customer_id = ? AND status = 'active') AS active_user_count,
       (SELECT COALESCE(SUM(amount_cents), 0) FROM account_transactions
        WHERE customer_id = ? AND type = 'recharge') AS total_recharge_cents,
       (SELECT COUNT(*) FROM deposit_refund_requests
        WHERE customer_id = ? AND status = 'pending') AS pending_refund_count`,
    [customerId, customerId, customerId]
  )
  res.json({
    activeUserCount: Number(summary.active_user_count),
    totalRechargeCents: Number(summary.total_recharge_cents),
    pendingRefundCount: Number(summary.pending_refund_count)
  })
}))

router.get('/transactions', asyncHandler(async (req, res) => {
  const limit = normalizeLimit(req.query.limit)
  const offset = normalizeOffset(req.query.offset)
  const keyword = String(req.query.q || '').trim()
  const userId = String(req.query.userId || '').trim()
  const params = [req.user.customer_id]
  let filterSql = ''
  if (userId) {
    filterSql += ' AND t.user_id = ?'
    params.push(userId)
  }
  if (keyword) {
    filterSql += ` AND (
      t.order_no LIKE ?
      OR r.order_no LIKE ?
      OR u.username LIKE ?
      OR u.display_name LIKE ?
      OR v.name LIKE ?
      OR v.sn LIKE ?
      OR t.title LIKE ?
    )`
    const likeKeyword = `%${keyword}%`
    params.push(likeKeyword, likeKeyword, likeKeyword, likeKeyword, likeKeyword, likeKeyword, likeKeyword)
  }

  const rows = await query(
    `SELECT t.id, t.user_id, t.order_no AS transaction_order_no, t.type, t.title, t.amount_cents, t.balance_after_cents,
            t.remark, t.created_at,
            u.username, u.display_name,
            r.vehicle_id AS source_vehicle_id,
            r.mode AS source_mode,
            r.period_key AS source_period_key,
            r.order_no AS source_order_no,
            r.amount_cents AS source_amount_cents,
            r.status AS source_status,
            v.name AS source_vehicle_name,
            v.sn AS source_vehicle_sn
     FROM account_transactions t
     JOIN users u ON u.id = t.user_id AND u.customer_id = t.customer_id
     LEFT JOIN vehicle_billing_records r
       ON r.customer_id = t.customer_id
      AND r.user_id = t.user_id
      AND (
        t.remark = CONCAT('vehicle ', r.vehicle_id, ' ', r.mode, ' ', r.period_key)
        OR t.remark = CONCAT('vehicle ', r.vehicle_id, ' ', r.period_key)
     )
     LEFT JOIN vehicles v ON v.id = r.vehicle_id
     WHERE t.customer_id = ?${filterSql}
     ORDER BY t.created_at DESC, t.id DESC
     LIMIT ${limit + 1} OFFSET ${offset}`,
    params
  )
  const items = rows.slice(0, limit)

  res.json({
    items: items.map((row) => ({
      id: row.id,
      userId: row.user_id,
      username: row.username,
      displayName: row.display_name || row.username,
      type: row.type,
      title: row.title,
      amountCents: row.amount_cents,
      balanceAfterCents: row.balance_after_cents,
      remark: row.remark,
      orderNo: row.transaction_order_no || row.source_order_no || '',
      source: buildBillingSource({
        vehicle_id: row.source_vehicle_id,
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

router.post('/transactions/backup', asyncHandler(async (req, res) => {
  const userId = normalizeUserId(req.body?.userId)
  const records = await loadTransactionBackupRows(query, req.user.customer_id, userId)
  const backup = await createTransactionBackup({
    customerId: req.user.customer_id,
    userId,
    records
  })
  res.status(201).json({ backup })
}))

router.delete('/transactions', asyncHandler(async (req, res) => {
  const userId = normalizeUserId(req.body?.userId || req.query.userId)
  const result = await withTransaction(async (connection) => {
    const records = await loadTransactionBackupRows(connection, req.user.customer_id, userId, true)
    if (records.length === 0) return { deletedCount: 0, backup: null }

    const backup = await createTransactionBackup({
      customerId: req.user.customer_id,
      userId,
      records
    })
    const params = [req.user.customer_id]
    const userFilter = userId ? ' AND user_id = ?' : ''
    if (userId) params.push(userId)
    const [deleteResult] = await connection.execute(
      `DELETE FROM account_transactions WHERE customer_id = ?${userFilter}`,
      params
    )
    return { deletedCount: Number(deleteResult.affectedRows || 0), backup }
  })
  res.json(result)
}))

function normalizeUserId(value) {
  return String(value || '').trim()
}

async function loadTransactionBackupRows(executor, customerId, userId, lockRows = false) {
  const params = [customerId]
  const userFilter = userId ? ' AND t.user_id = ?' : ''
  if (userId) params.push(userId)
  const sql = `SELECT t.id, t.customer_id, t.user_id, t.order_no, t.type, t.title,
                      t.amount_cents, t.balance_after_cents, t.remark, t.created_at,
                      u.username, u.display_name
               FROM account_transactions t
               JOIN users u ON u.id = t.user_id AND u.customer_id = t.customer_id
               WHERE t.customer_id = ?${userFilter}
               ORDER BY t.created_at DESC, t.id DESC${lockRows ? ' FOR UPDATE' : ''}`
  if (typeof executor === 'function') return executor(sql, params)
  const [rows] = await executor.execute(sql, params)
  return rows
}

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

export default router
