import { Router } from 'express'
import { authenticate, requireAdmin } from '../middleware/auth.js'
import { query, withTransaction } from '../db.js'
import { newId, newVehicleBindingCode, newVehiclePublicId } from '../utils/ids.js'
import { createPasswordHash } from '../utils/password.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { httpError } from '../utils/httpError.js'
import {
  isFeatureEnabled, loadCustomerFeatures, loadDefaultCustomerId, updateCustomerFeature
} from '../services/featureService.js'
import { updateAssignedVehicleLease } from '../services/leaseService.js'
import { parseStatusJson } from '../utils/statusNormalizer.js'
import { isVehicleOnline } from '../utils/vehicleOnline.js'
import {
  buildNextBillingInfo,
  buildBillingSource,
  clearOverdueForUser,
  formatMoney,
  runBillingForUser,
  settleOverdueForUser
} from '../services/billingService.js'
import { nextOrderNo, ORDER_PREFIX } from '../services/orderService.js'
import {
  createAnnouncementMessages,
  createAutomaticUserMessage,
  createConnectionExecutor
} from '../services/messageService.js'
import { createFaultStatusMessages } from '../services/automaticMessageService.js'
import {
  invalidateUserStatusSubscriptions,
  invalidateVehicleStatusSubscriptions,
  publishVehicleStatusSnapshots
} from '../ws/statusHub.js'

const router = Router()

router.use(authenticate, requireAdmin)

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

router.get('/deposits', asyncHandler(async (req, res) => {
  const keyword = String(req.query.q || '').trim()
  const status = String(req.query.status || '').trim()
  if (status && !['paid', 'unpaid', 'refunded', 'waived', 'refund_pending'].includes(status)) {
    return res.status(400).json({ message: '押金状态不合法' })
  }

  const params = [req.user.customer_id]
  let filterSql = ''
  if (keyword) {
    filterSql += ` AND (
      v.name LIKE ? OR v.sn LIKE ? OR v.id LIKE ?
      OR bound_user.display_name LIKE ? OR bound_user.username LIKE ?
    )`
    const likeKeyword = `%${keyword}%`
    params.push(likeKeyword, likeKeyword, likeKeyword, likeKeyword, likeKeyword)
  }
  const statusFilters = {
    paid: ` AND d.status = 'paid'`,
    unpaid: ` AND COALESCE(d.amount_cents, 0) > 0 AND COALESCE(d.status, 'unpaid') = 'unpaid'`,
    refunded: ` AND d.status = 'refunded'`,
    waived: ` AND d.vehicle_id IS NOT NULL AND (COALESCE(d.amount_cents, 0) = 0 OR d.status = 'waived')`,
    refund_pending: ` AND refund_request.id IS NOT NULL`
  }
  filterSql += statusFilters[status] || ''

  const pendingRefundJoinSql = `
    LEFT JOIN (
      SELECT customer_id, vehicle_id, MAX(id) AS request_id
      FROM deposit_refund_requests
      WHERE status = 'pending'
      GROUP BY customer_id, vehicle_id
    ) pending_refund
      ON pending_refund.customer_id = v.customer_id
     AND pending_refund.vehicle_id = v.id
    LEFT JOIN deposit_refund_requests refund_request ON refund_request.id = pending_refund.request_id`

  const rows = await query(
    `SELECT v.id AS vehicle_id, v.name AS vehicle_name, v.sn AS vehicle_sn, v.status AS vehicle_status,
            d.amount_cents, d.paid_cents, d.status, d.paid_at, d.refunded_at, d.remark, d.updated_at,
            bound_user.id AS bound_user_id, bound_user.display_name AS bound_user_display_name,
            bound_user.username AS bound_username,
            refund_request.id AS refund_request_id,
            refund_request.amount_cents AS refund_request_amount_cents,
            refund_request.requested_at AS refund_requested_at
     FROM vehicles v
     LEFT JOIN vehicle_deposits d ON d.vehicle_id = v.id
     LEFT JOIN user_vehicles uv ON uv.vehicle_id = v.id
     LEFT JOIN users bound_user ON bound_user.id = uv.user_id AND bound_user.role = 'user'
     ${pendingRefundJoinSql}
     WHERE v.customer_id = ?${filterSql}
     ORDER BY CASE WHEN refund_request.id IS NULL THEN 1 ELSE 0 END, v.created_at DESC`,
    params
  )

  const statsRows = await query(
    `SELECT COUNT(v.id) AS vehicle_count,
            COALESCE(SUM(COALESCE(d.amount_cents, 0)), 0) AS total_amount_cents,
            COALESCE(SUM(CASE WHEN d.status = 'paid' THEN d.paid_cents ELSE 0 END), 0) AS paid_amount_cents,
            SUM(CASE
              WHEN COALESCE(d.amount_cents, 0) > 0 AND COALESCE(d.status, 'unpaid') = 'unpaid' THEN 1
              ELSE 0
            END) AS unpaid_count,
            SUM(CASE WHEN d.status = 'paid' THEN 1 ELSE 0 END) AS paid_count,
            SUM(CASE WHEN d.status = 'refunded' THEN 1 ELSE 0 END) AS refunded_count,
            SUM(CASE
              WHEN d.vehicle_id IS NOT NULL AND (COALESCE(d.amount_cents, 0) = 0 OR d.status = 'waived') THEN 1
              ELSE 0
            END) AS waived_count,
            SUM(CASE WHEN refund_request.id IS NOT NULL THEN 1 ELSE 0 END) AS pending_refund_count
     FROM vehicles v
     LEFT JOIN vehicle_deposits d ON d.vehicle_id = v.id
     ${pendingRefundJoinSql}
     WHERE v.customer_id = ?`,
    [req.user.customer_id]
  )

  res.json({
    items: rows.map(toClientAdminDeposit),
    stats: toClientAdminDepositStats(statsRows[0] || {})
  })
}))

router.get('/deposit-refunds', asyncHandler(async (req, res) => {
  const status = String(req.query.status || '').trim()
  const requestId = String(req.query.requestId || '').trim()
  if (status && !['pending', 'approved', 'rejected'].includes(status)) {
    return res.status(400).json({ message: '审核状态不合法' })
  }
  if (requestId && !/^\d+$/.test(requestId)) {
    return res.status(400).json({ message: '申请编号不合法' })
  }

  const params = [req.user.customer_id]
  const statusFilterSql = status ? ' AND r.status = ?' : ''
  if (status) params.push(status)
  const requestFilterSql = requestId ? ' AND r.id = ?' : ''
  if (requestId) params.push(requestId)
  const rows = await query(
    `SELECT r.id, r.vehicle_id, r.user_id, r.amount_cents, r.status,
            r.reviewed_by, r.review_remark, r.requested_at, r.reviewed_at,
            v.name AS vehicle_name, v.sn AS vehicle_sn,
            requester.display_name AS requester_display_name,
            requester.username AS requester_username,
            reviewer.display_name AS reviewer_display_name,
            reviewer.username AS reviewer_username
     FROM deposit_refund_requests r
     JOIN vehicles v ON v.id = r.vehicle_id
     JOIN users requester ON requester.id = r.user_id
     LEFT JOIN users reviewer ON reviewer.id = r.reviewed_by
     WHERE r.customer_id = ?${statusFilterSql}${requestFilterSql}
     ORDER BY CASE r.status WHEN 'pending' THEN 0 ELSE 1 END, r.requested_at DESC
     LIMIT 100`,
    params
  )

  res.json({ items: rows.map(toClientDepositRefundRequest) })
}))

router.put('/deposit-refunds/:requestId/review', asyncHandler(async (req, res) => {
  const action = String(req.body?.action || '').trim()
  const reviewRemark = String(req.body?.remark || '').trim().slice(0, 255)
  if (!['approved', 'rejected'].includes(action)) {
    return res.status(400).json({ message: '审核操作不合法' })
  }

  const result = await withTransaction(async (connection) => {
    const [requests] = await connection.execute(
      `SELECT r.id, r.customer_id, r.vehicle_id, r.user_id, r.amount_cents, r.status,
              v.name AS vehicle_name, v.sn AS vehicle_sn
       FROM deposit_refund_requests r
       JOIN vehicles v ON v.id = r.vehicle_id
       WHERE r.id = ? AND r.customer_id = ?
       LIMIT 1
       FOR UPDATE`,
      [req.params.requestId, req.user.customer_id]
    )
    const refundRequest = requests[0]
    if (!refundRequest) throw httpError(404, '押金退还申请不存在')
    if (refundRequest.status !== 'pending') throw httpError(409, '该申请已完成审核')

    const execute = createConnectionExecutor(connection)
    if (action === 'rejected') {
      await connection.execute(
        `UPDATE deposit_refund_requests
         SET status = 'rejected', reviewed_by = ?, review_remark = ?, reviewed_at = NOW()
         WHERE id = ?`,
        [req.user.id, reviewRemark, refundRequest.id]
      )
      await createAutomaticUserMessage({
        customerId: refundRequest.customer_id,
        userId: refundRequest.user_id,
        vehicleId: refundRequest.vehicle_id,
        eventType: 'deposit_refund_rejected',
        eventKey: String(refundRequest.id),
        level: 'warn',
        title: '押金退还申请未通过',
        content: reviewRemark || '管理员未通过本次押金退还申请'
      }, execute)
      return {
        id: refundRequest.id,
        vehicleId: refundRequest.vehicle_id,
        status: 'rejected'
      }
    }

    const [deposits] = await connection.execute(
      `SELECT paid_cents, status
       FROM vehicle_deposits
       WHERE vehicle_id = ? AND customer_id = ?
       LIMIT 1
       FOR UPDATE`,
      [refundRequest.vehicle_id, refundRequest.customer_id]
    )
    const deposit = deposits[0]
    const refundAmountCents = Number(refundRequest.amount_cents || 0)
    if (!deposit || deposit.status !== 'paid' || Number(deposit.paid_cents || 0) !== refundAmountCents) {
      throw httpError(409, '押金状态已变化，无法完成退款')
    }

    const [users] = await connection.execute(
      `SELECT balance_cents
       FROM users
       WHERE id = ? AND customer_id = ?
       LIMIT 1
       FOR UPDATE`,
      [refundRequest.user_id, refundRequest.customer_id]
    )
    const user = users[0]
    if (!user) throw httpError(404, '退款用户不存在')

    const nextBalance = Number(user.balance_cents || 0) + refundAmountCents
    const orderNo = await nextOrderNo(connection, ORDER_PREFIX.adjustment)
    await connection.execute(
      `UPDATE users SET balance_cents = ? WHERE id = ? AND customer_id = ?`,
      [nextBalance, refundRequest.user_id, refundRequest.customer_id]
    )
    await connection.execute(
      `UPDATE vehicle_deposits
       SET paid_cents = 0, status = 'refunded', refunded_at = NOW(), updated_at = NOW()
       WHERE vehicle_id = ? AND customer_id = ?`,
      [refundRequest.vehicle_id, refundRequest.customer_id]
    )
    await connection.execute(
      `UPDATE deposit_refund_requests
       SET status = 'approved', reviewed_by = ?, review_remark = ?, reviewed_at = NOW()
       WHERE id = ?`,
      [req.user.id, reviewRemark, refundRequest.id]
    )
    await connection.execute(
      `INSERT INTO account_transactions
       (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
       VALUES (?, ?, ?, 'adjust', ?, ?, ?, ?)`,
      [
        refundRequest.customer_id,
        refundRequest.user_id,
        orderNo,
        `押金退还：${refundRequest.vehicle_name || refundRequest.vehicle_id}`,
        refundAmountCents,
        nextBalance,
        `deposit_refund ${refundRequest.vehicle_id} request ${refundRequest.id}`
      ]
    )
    await createAutomaticUserMessage({
      customerId: refundRequest.customer_id,
      userId: refundRequest.user_id,
      vehicleId: refundRequest.vehicle_id,
      eventType: 'deposit_refund_approved',
      eventKey: String(refundRequest.id),
      title: '押金已退还',
      content: `¥${formatMoney(refundAmountCents)} 已退回账户余额`
    }, execute)

    return {
      id: refundRequest.id,
      vehicleId: refundRequest.vehicle_id,
      amountCents: refundAmountCents,
      balanceCents: nextBalance,
      orderNo,
      status: 'approved'
    }
  })

  if (result.status === 'approved') {
    await publishVehicleStatusSnapshots([result.vehicleId])
  }
  res.json({ success: true, data: result })
}))

router.put('/faults/:faultId/status', asyncHandler(async (req, res) => {
  const status = String(req.body?.status || '').trim()
  if (!['processing', 'resolved'].includes(status)) {
    return res.status(400).json({ message: '故障处理状态不合法' })
  }

  const updated = await withTransaction(async (connection) => {
    const [vehicles] = await connection.execute(
      `SELECT id, name AS vehicle_name, sn AS vehicle_sn
       FROM vehicles
       WHERE id = (SELECT vehicle_id FROM vehicle_faults WHERE id = ? AND customer_id = ?)
       FOR UPDATE`,
      [req.params.faultId, req.user.customer_id]
    )
    const vehicle = vehicles[0]
    if (!vehicle) throw httpError(404, '故障记录不存在')

    const [rows] = await connection.execute(
      `SELECT id, customer_id, vehicle_id, title, status
       FROM vehicle_faults
       WHERE id = ? AND customer_id = ?
       LIMIT 1 FOR UPDATE`,
      [req.params.faultId, req.user.customer_id]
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
        [status, req.user.id, status, req.params.faultId, req.user.customer_id]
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
      [req.params.faultId, req.user.customer_id]
    )
    return updatedRows[0]
  })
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

router.get('/users', asyncHandler(async (req, res) => {
  const keyword = String(req.query.q || '').trim()
  const params = [req.user.customer_id]
  let filterSql = ''

  if (keyword) {
    filterSql = ` AND (
      u.username LIKE ?
      OR u.display_name LIKE ?
      OR u.phone LIKE ?
    )`
    const likeKeyword = `%${keyword}%`
    params.push(likeKeyword, likeKeyword, likeKeyword)
  }

  const rows = await query(
    `SELECT u.id, u.username, u.role, u.display_name, u.status, u.balance_cents, u.created_at,
            u.phone, u.avatar_url,
            (SELECT COALESCE(SUM(t.amount_cents), 0) FROM account_transactions t
             WHERE t.customer_id = u.customer_id AND t.user_id = u.id AND t.type = 'recharge') AS total_recharge_cents,
            COALESCE(overdue.overdue_count, 0) AS overdue_count,
            COALESCE(overdue.overdue_cents, 0) AS overdue_cents,
            COUNT(v.id) AS vehicle_count,
            COALESCE(
              JSON_ARRAYAGG(
                CASE
                  WHEN v.id IS NULL THEN NULL
                  ELSE JSON_OBJECT(
                    'id', v.id,
                    'name', v.name,
                    'sn', v.sn,
                    'status', v.status,
                    'statusUpdatedAt', s.updated_at,
                    'bindingStartedAt', uv.created_at,
                    'leaseExpiresAt', uv.lease_expires_at,
                    'billingMode', 'day',
                    'billingAmountCents', b.amount_cents,
                    'billingEnabled', b.enabled,
                    'billingUpdatedAt', b.updated_at,
                    'lastPeriodKey', r.last_period_key
                  )
                END
              ),
              JSON_ARRAY()
            ) AS vehicles
     FROM users u
     LEFT JOIN user_vehicles uv ON uv.user_id = u.id
     LEFT JOIN vehicles v ON v.id = uv.vehicle_id AND v.customer_id = u.customer_id
     LEFT JOIN vehicle_status_latest s ON s.vehicle_id = v.id
     LEFT JOIN vehicle_billing_settings b ON b.vehicle_id = v.id
     LEFT JOIN (
       SELECT vehicle_id, mode, MAX(period_key) AS last_period_key
       FROM vehicle_billing_records
       GROUP BY vehicle_id, mode
     ) r ON r.vehicle_id = v.id AND r.mode = 'day'
     LEFT JOIN (
       SELECT customer_id, user_id, COUNT(*) AS overdue_count, COALESCE(SUM(amount_cents), 0) AS overdue_cents
       FROM vehicle_billing_records
       WHERE status = 'overdue'
       GROUP BY customer_id, user_id
     ) overdue ON overdue.customer_id = u.customer_id AND overdue.user_id = u.id
     WHERE u.customer_id = ? AND u.status = 'active'${filterSql}
     GROUP BY u.id
     ORDER BY u.created_at DESC, u.id DESC`,
    params
  )
  const now = Date.now()
  res.json({
    items: rows.map(({ phone, ...row }) => {
      const vehicles = parseJsonArray(row.vehicles).filter(Boolean).map(({ status, statusUpdatedAt, ...vehicle }) => ({
        ...vehicle,
        online: status === 'active' && isVehicleOnline(statusUpdatedAt, now),
        billingMode: 'day',
        billingAmountCents: vehicle.billingAmountCents ?? 0,
        ...buildNextBillingInfo({
          ...vehicle,
          balanceCents: row.balance_cents
        })
      }))
      const onlineVehicleCount = vehicles.filter((vehicle) => vehicle.online).length
      return {
        ...row,
        phone_masked: /^\d{11}$/.test(phone) ? `${phone.slice(0, 3)}****${phone.slice(-4)}` : '',
        total_recharge_cents: Number(row.total_recharge_cents),
        online_vehicle_count: onlineVehicleCount,
        offline_vehicle_count: vehicles.length - onlineVehicleCount,
        vehicles,
        vehicle_ids: vehicles.map((vehicle) => vehicle.id)
      }
    })
  })
}))

router.get('/transactions', asyncHandler(async (req, res) => {
  const limit = normalizeLimit(req.query.limit)
  const offset = normalizeOffset(req.query.offset)
  const keyword = String(req.query.q || '').trim()
  const params = [req.user.customer_id]
  let filterSql = ''
  if (keyword) {
    filterSql = ` AND (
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
     ORDER BY t.created_at DESC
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

router.post('/users', asyncHandler(async (req, res) => {
  const { username, password, role = 'user', displayName = '', vehicleIds = [] } = req.body || {}
  if (!username || !password) {
    return res.status(400).json({ message: '账号和密码必填' })
  }
  if (!['admin', 'user'].includes(role)) {
    return res.status(400).json({ message: '角色不合法' })
  }

  const userId = newId()
  await withTransaction(async (connection) => {
    await connection.execute(
      `INSERT INTO users (id, customer_id, username, password_hash, role, display_name)
       VALUES (?, ?, ?, ?, ?, ?)`,
      [userId, req.user.customer_id, username, createPasswordHash(password), role, displayName]
    )
    await replaceUserVehicles(connection, req.user.customer_id, userId, vehicleIds)
  })
  const billingResult = await runBillingForUser(userId, req.user.customer_id)
  await publishBillingSnapshots(billingResult)

  res.status(201).json({
    id: userId,
    billingResult: normalizeBillingResult({}, billingResult)
  })
}))

router.put('/users/:userId', asyncHandler(async (req, res) => {
  const { displayName, role, status, password, vehicleIds } = req.body || {}
  const shouldInvalidateStatus = role !== undefined || status !== undefined || Array.isArray(vehicleIds)

  await withTransaction(async (connection) => {
    const fields = []
    const params = []

    if (displayName !== undefined) {
      fields.push('display_name = ?')
      params.push(displayName)
    }
    if (role !== undefined) {
      if (!['admin', 'user'].includes(role)) throw httpError(400, '角色不合法')
      fields.push('role = ?')
      params.push(role)
    }
    if (status !== undefined) {
      if (!['active', 'disabled'].includes(status)) throw httpError(400, '状态不合法')
      fields.push('status = ?')
      params.push(status)
    }
    if (password) {
      fields.push('password_hash = ?')
      params.push(createPasswordHash(password))
    }

    if (fields.length > 0) {
      params.push(req.params.userId, req.user.customer_id)
      await connection.execute(
        `UPDATE users SET ${fields.join(', ')} WHERE id = ? AND customer_id = ?`,
        params
      )
    }

    await releaseBindingsIfUserInactive(connection, req.user.customer_id, req.params.userId)

    if (Array.isArray(vehicleIds)) {
      await replaceUserVehicles(connection, req.user.customer_id, req.params.userId, vehicleIds)
    }
  })

  if (shouldInvalidateStatus) {
    invalidateUserStatusSubscriptions(req.params.userId)
  }
  const settleResult = await settleOverdueForUser(req.params.userId, req.user.customer_id)
  const billingResult = await runBillingForUser(req.params.userId, req.user.customer_id)
  await publishBillingSnapshots(settleResult, billingResult)

  res.json({
    success: true,
    billingResult: normalizeBillingResult(settleResult, billingResult)
  })
}))

router.delete('/users/:userId', asyncHandler(async (req, res) => {
  if (req.params.userId === req.user.id) {
    return res.status(400).json({ message: '不能移除当前登录账号' })
  }

  const removed = await withTransaction(async (connection) => {
    const [users] = await connection.execute(
      `SELECT id FROM users
       WHERE id = ? AND customer_id = ? AND status != 'disabled'
       LIMIT 1`,
      [req.params.userId, req.user.customer_id]
    )
    if (users.length === 0) return false

    await clearUserHenhouseAssignments(connection, req.user.customer_id, req.params.userId)
    await connection.execute(
      `DELETE uv FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.user_id = ? AND u.customer_id = ?`,
      [req.params.userId, req.user.customer_id]
    )
    await connection.execute(
      `UPDATE users
       SET status = 'disabled',
           username = ?,
           phone = '',
           email = ''
      WHERE id = ? AND customer_id = ?`,
      [`deleted_${req.params.userId.slice(0, 8)}_${Date.now()}`, req.params.userId, req.user.customer_id]
    )
    return true
  })

  if (!removed) {
    return res.status(404).json({ message: '用户不存在或无权管理' })
  }

  invalidateUserStatusSubscriptions(req.params.userId, '账号已被移除，实时状态连接已断开')
  res.json({ success: true })
}))

router.post('/users/:userId/balance', asyncHandler(async (req, res) => {
  const { balanceCents = 0 } = req.body || {}
  const nextBalance = Number(balanceCents)
  if (!Number.isInteger(nextBalance) || nextBalance < 0) {
    return res.status(400).json({ message: '余额金额不合法' })
  }

  const orderNo = await withTransaction(async (connection) => {
    const [users] = await connection.execute(
      `SELECT id, customer_id, balance_cents
       FROM users
       WHERE id = ? AND customer_id = ?
       LIMIT 1`,
      [req.params.userId, req.user.customer_id]
    )
    const target = users[0]
    if (!target) throw httpError(404, '用户不存在或无权管理')

    const diff = nextBalance - Number(target.balance_cents || 0)
    const transactionOrderNo = await nextOrderNo(connection, ORDER_PREFIX.adjustment)
    await connection.execute(
      `UPDATE users SET balance_cents = ? WHERE id = ? AND customer_id = ?`,
      [nextBalance, req.params.userId, req.user.customer_id]
    )
    await connection.execute(
      `INSERT INTO account_transactions
       (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
       VALUES (?, ?, ?, 'adjust', '管理员调整余额', ?, ?, ?)`,
      [req.user.customer_id, req.params.userId, transactionOrderNo, diff, nextBalance, `管理员 ${req.user.username} 设置余额`]
    )
    return transactionOrderNo
  })

  const settleResult = await settleOverdueForUser(req.params.userId, req.user.customer_id)
  const billingResult = await runBillingForUser(req.params.userId, req.user.customer_id)
  await publishBillingSnapshots(settleResult, billingResult)

  res.json({
    success: true,
    orderNo,
    billingResult: normalizeBillingResult(settleResult, billingResult)
  })
}))

router.post('/users/:userId/overdue/clear', asyncHandler(async (req, res) => {
  const result = await clearOverdueForUser(req.params.userId, req.user.customer_id, req.user.username)
  await publishBillingSnapshots(result)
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

router.get('/vehicles', asyncHandler(async (req, res) => {
  const keyword = String(req.query.q || '').trim()
  const params = [req.user.customer_id]
  let filterSql = ''

  if (keyword) {
    filterSql = ` AND (
      v.name LIKE ?
      OR v.sn LIKE ?
      OR v.id LIKE ?
      OR v.remark LIKE ?
    )`
    const likeKeyword = `%${keyword}%`
    params.push(likeKeyword, likeKeyword, likeKeyword, likeKeyword)
  }

  const rows = await query(
    `SELECT v.id, v.name, v.sn, v.remark, v.status, v.last_online_at,
            v.binding_code AS bindingCode,
            s.overall_level, s.updated_at, s.status_json,
            'day' AS billing_mode, b.amount_cents AS billing_amount_cents, b.enabled AS billing_enabled,
            d.amount_cents AS deposit_amount_cents, d.paid_cents AS deposit_paid_cents,
            d.status AS deposit_status, d.remark AS deposit_remark
     FROM vehicles v
     LEFT JOIN vehicle_status_latest s ON s.vehicle_id = v.id
     LEFT JOIN vehicle_billing_settings b ON b.vehicle_id = v.id
     LEFT JOIN vehicle_deposits d ON d.vehicle_id = v.id
     WHERE v.customer_id = ?${filterSql}
     ORDER BY v.created_at DESC`,
    params
  )
  const now = Date.now()
  const items = rows.map(({ status_json: statusJson, ...row }) => {
    const online = row.status === 'active' && isVehicleOnline(row.updated_at, now)
    const status = online ? parseStatusJson(statusJson, { updatedAt: row.updated_at }) : null
    return {
      ...row,
      online,
      overallLevel: online ? (status?.overall?.level || row.overall_level || 'UNKNOWN') : 'UNKNOWN',
      batteryPercent: status?.battery?.percent ?? null,
      collectedEggsToday: status?.collectedEggsToday ?? status?.eggCount ?? status?.pickupCount ?? null
    }
  })
  res.json({ items })
}))

router.post('/vehicles', asyncHandler(async (req, res) => {
  const { name, sn, remark = '' } = req.body || {}
  if (!name || !sn) {
    return res.status(400).json({ message: '车辆名称和 SN 必填' })
  }

  const id = newId()
  await query(
    `INSERT INTO vehicles (id, public_id, customer_id, name, sn, remark)
     VALUES (?, ?, ?, ?, ?, ?)`,
    [id, newVehiclePublicId(), req.user.customer_id, name, sn, remark]
  )
  res.status(201).json({ id })
}))

router.post('/vehicles/:vehicleId/binding-code', asyncHandler(async (req, res) => {
  const bindingCode = newVehicleBindingCode()
  const result = await query(
    `UPDATE vehicles SET binding_code = ?, updated_at = updated_at
     WHERE id = ? AND customer_id = ?`,
    [bindingCode, req.params.vehicleId, req.user.customer_id]
  )
  if (result.affectedRows === 0) return res.status(404).json({ message: '车辆不存在或无权管理' })
  res.json({ bindingCode })
}))

router.put('/vehicles/:vehicleId', asyncHandler(async (req, res) => {
  const { name, remark, status } = req.body || {}
  const fields = []
  const params = []

  if (name !== undefined) {
    fields.push('name = ?')
    params.push(name)
  }
  if (remark !== undefined) {
    fields.push('remark = ?')
    params.push(remark)
  }
  if (status !== undefined) {
    if (!['active', 'disabled'].includes(status)) {
      return res.status(400).json({ message: '状态不合法' })
    }
    fields.push('status = ?')
    params.push(status)
  }

  if (fields.length === 0) return res.json({ success: true })

  params.push(req.params.vehicleId, req.user.customer_id)
  await query(
    `UPDATE vehicles SET ${fields.join(', ')} WHERE id = ? AND customer_id = ?`,
    params
  )
  if (status === 'disabled') {
    invalidateVehicleStatusSubscriptions(req.params.vehicleId, '车辆已禁用，实时状态连接已断开')
  }
  res.json({ success: true })
}))

router.delete('/vehicles/:vehicleId', asyncHandler(async (req, res) => {
  const result = await query(
    `DELETE FROM vehicles WHERE id = ? AND customer_id = ?`,
    [req.params.vehicleId, req.user.customer_id]
  )

  if (result.affectedRows === 0) {
    return res.status(404).json({ message: '车辆不存在或无权管理' })
  }

  invalidateVehicleStatusSubscriptions(req.params.vehicleId, '车辆已移除，实时状态连接已断开')
  res.json({ success: true })
}))

router.post('/vehicles/:vehicleId/auth-key', asyncHandler(async (req, res) => {
  const { secret } = req.body || {}
  if (!secret) {
    return res.status(400).json({ message: '密钥必填' })
  }

  const vehicles = await query(
    `SELECT v.id, d.amount_cents AS deposit_amount_cents, d.status AS deposit_status
     FROM vehicles v
     LEFT JOIN vehicle_deposits d ON d.vehicle_id = v.id
     WHERE v.id = ? AND v.customer_id = ?
     LIMIT 1`,
    [req.params.vehicleId, req.user.customer_id]
  )
  if (vehicles.length === 0) {
    return res.status(404).json({ message: '车辆不存在或无权管理' })
  }

  await query(
    `INSERT INTO vehicle_auth_keys (vehicle_id, auth_key_hash)
     VALUES (?, ?)
     ON DUPLICATE KEY UPDATE auth_key_hash = VALUES(auth_key_hash), status = 'active'`,
    [req.params.vehicleId, createPasswordHash(secret)]
  )

  res.json({ success: true })
}))

router.post('/vehicles/:vehicleId/billing', asyncHandler(async (req, res) => {
  const { amountCents = 0, enabled = true } = req.body || {}
  const mode = 'day'

  const amount = Number(amountCents)
  if (!Number.isInteger(amount) || amount < 0) {
    return res.status(400).json({ message: '扣费金额不合法' })
  }

  const vehicles = await query(
    `SELECT id FROM vehicles WHERE id = ? AND customer_id = ? LIMIT 1`,
    [req.params.vehicleId, req.user.customer_id]
  )
  if (vehicles.length === 0) {
    return res.status(404).json({ message: '车辆不存在或无权管理' })
  }

  await query(
    `INSERT INTO vehicle_billing_settings (vehicle_id, mode, amount_cents, enabled)
     VALUES (?, ?, ?, ?)
     ON DUPLICATE KEY UPDATE
       mode = VALUES(mode),
       amount_cents = VALUES(amount_cents),
       enabled = VALUES(enabled)`,
    [req.params.vehicleId, mode, amount, enabled ? 1 : 0]
  )

  res.json({ success: true })
}))

router.post('/vehicles/:vehicleId/deposit', asyncHandler(async (req, res) => {
  const amountCents = Number(req.body?.amountCents || 0)
  const remark = String(req.body?.remark || '').trim().slice(0, 255)
  if (!Number.isInteger(amountCents) || amountCents < 0) {
    return res.status(400).json({ message: '押金金额不合法' })
  }

  const vehicles = await query(
    `SELECT id FROM vehicles WHERE id = ? AND customer_id = ? LIMIT 1`,
    [req.params.vehicleId, req.user.customer_id]
  )
  if (vehicles.length === 0) {
    return res.status(404).json({ message: '车辆不存在或无权管理' })
  }

  const pendingRequests = await query(
    `SELECT id
     FROM deposit_refund_requests
     WHERE vehicle_id = ? AND customer_id = ? AND status = 'pending'
     LIMIT 1`,
    [req.params.vehicleId, req.user.customer_id]
  )
  if (pendingRequests.length > 0) {
    return res.status(409).json({ message: '该车辆存在待审核退款申请，暂不能修改押金' })
  }
  const currentDeposit = vehicles[0]
  if (
    currentDeposit.deposit_status === 'paid'
    && Number(currentDeposit.deposit_amount_cents || 0) !== amountCents
  ) {
    return res.status(409).json({ message: '已缴押金金额不可直接修改，请先完成退还流程' })
  }

  await query(
    `INSERT INTO vehicle_deposits (vehicle_id, customer_id, amount_cents, paid_cents, status, remark)
     VALUES (?, ?, ?, 0, ?, ?)
     ON DUPLICATE KEY UPDATE
       amount_cents = VALUES(amount_cents),
       paid_cents = CASE
         WHEN status = 'paid' AND VALUES(amount_cents) >= paid_cents THEN paid_cents
         WHEN status = 'paid' AND VALUES(amount_cents) < paid_cents THEN VALUES(amount_cents)
         ELSE 0
       END,
       status = CASE
         WHEN VALUES(amount_cents) = 0 THEN 'waived'
         WHEN status = 'paid' AND VALUES(amount_cents) <= paid_cents THEN 'paid'
         ELSE 'unpaid'
       END,
       paid_at = CASE
         WHEN VALUES(amount_cents) = 0 THEN NULL
         WHEN status = 'paid' AND VALUES(amount_cents) <= paid_cents THEN paid_at
         ELSE NULL
       END,
       remark = VALUES(remark)`,
    [req.params.vehicleId, req.user.customer_id, amountCents, amountCents > 0 ? 'unpaid' : 'waived', remark]
  )

  res.json({ success: true })
}))

router.put('/users/:userId/vehicles/:vehicleId/lease', asyncHandler(async (req, res) => {
  const { userId, vehicleId } = req.params
  const result = await updateAssignedVehicleLease({
    userId,
    vehicleId,
    customerId: req.user.customer_id,
    value: req.body?.leaseExpiresAt
  })
  res.json(result)
}))

router.post('/users/:userId/vehicles', asyncHandler(async (req, res) => {
  const { vehicleIds = [] } = req.body || {}
  await withTransaction(async (connection) => {
    await replaceUserVehicles(connection, req.user.customer_id, req.params.userId, vehicleIds)
  })
  invalidateUserStatusSubscriptions(req.params.userId)
  const settleResult = await settleOverdueForUser(req.params.userId, req.user.customer_id)
  const billingResult = await runBillingForUser(req.params.userId, req.user.customer_id)
  await publishBillingSnapshots(settleResult, billingResult)
  res.json({
    success: true,
    billingResult: normalizeBillingResult(settleResult, billingResult)
  })
}))

function normalizeBillingResult(settleResult = {}, billingResult = {}) {
  const result = {
    settled: Number(settleResult.settled || 0),
    paid: Number(billingResult.paid || 0),
    overdue: Number(billingResult.overdue || 0),
    skipped: Boolean(billingResult.skipped),
    orderNos: [...(settleResult.orderNos || []), ...(billingResult.orderNos || [])]
  }
  const messages = []
  if (result.settled > 0) messages.push(`补扣 ${result.settled} 笔`)
  if (result.paid > 0) messages.push(`新扣 ${result.paid} 笔`)
  if (result.overdue > 0) messages.push(`新增欠费 ${result.overdue} 笔`)
  result.message = messages.length > 0 ? messages.join('，') : '本次没有新增扣费'
  return result
}

async function publishBillingSnapshots(...results) {
  const vehicleIds = results.flatMap((result) => result?.vehicleIds || [])
  await publishVehicleStatusSnapshots(vehicleIds)
}

async function replaceUserVehicles(connection, customerId, userId, vehicleIds) {
  const [users] = await connection.execute(
    `SELECT id, role, status FROM users WHERE id = ? AND customer_id = ? LIMIT 1`,
    [userId, customerId]
  )
  if (users.length === 0) {
    throw httpError(404, '用户不存在或无权管理')
  }
  const user = users[0]

  if (user.role !== 'user' || user.status !== 'active') {
    await clearUserHenhouseAssignments(connection, customerId, userId)
    await connection.execute(
      `DELETE uv FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.user_id = ? AND u.customer_id = ?`,
      [userId, customerId]
    )
    return
  }

  if (!Array.isArray(vehicleIds) || vehicleIds.length === 0) {
    await clearUserHenhouseAssignments(connection, customerId, userId)
    await connection.execute(
      `DELETE uv FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.user_id = ? AND u.customer_id = ?`,
      [userId, customerId]
    )
    return
  }

  const [vehicles] = await connection.execute(
    `SELECT id FROM vehicles
     WHERE customer_id = ? AND id IN (${vehicleIds.map(() => '?').join(',')})`,
    [customerId, ...vehicleIds]
  )

  if (vehicles.length === 0) {
    await clearUserHenhouseAssignments(connection, customerId, userId)
    await connection.execute(
      `DELETE uv FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE uv.user_id = ? AND u.customer_id = ?`,
      [userId, customerId]
    )
    return
  }

  await releaseInactiveVehicleBindings(
    connection,
    customerId,
    vehicles.map((vehicle) => vehicle.id)
  )

  const [existingRows] = await connection.execute(
    `SELECT vehicle_id
     FROM user_vehicles
     WHERE user_id = ?`,
    [userId]
  )
  const existingVehicleIds = new Set(existingRows.map((row) => row.vehicle_id))

  if (user.role === 'user' && vehicles.length > 0) {
    const [conflicts] = await connection.execute(
      `SELECT uv.vehicle_id
       FROM user_vehicles uv
       JOIN users u ON u.id = uv.user_id
       WHERE u.customer_id = ?
         AND u.role = 'user'
         AND uv.user_id != ?
         AND uv.vehicle_id IN (${vehicles.map(() => '?').join(',')})`,
      [customerId, userId, ...vehicles.map((vehicle) => vehicle.id)]
    )
    if (conflicts.length > 0) {
      throw httpError(409, '同一辆车只能绑定一个普通用户')
    }
  }

  const keepVehicleIds = vehicles.map((vehicle) => vehicle.id)
  await clearUserHenhouseAssignments(connection, customerId, userId, keepVehicleIds)
  await connection.execute(
    `DELETE uv FROM user_vehicles uv
     JOIN users u ON u.id = uv.user_id
     WHERE uv.user_id = ?
       AND u.customer_id = ?
       AND uv.vehicle_id NOT IN (${keepVehicleIds.map(() => '?').join(',')})`,
    [userId, customerId, ...keepVehicleIds]
  )

  for (const vehicle of vehicles) {
    await connection.execute(
      `INSERT IGNORE INTO user_vehicles (user_id, vehicle_id) VALUES (?, ?)`,
      [userId, vehicle.id]
    )
    if (!existingVehicleIds.has(vehicle.id)) {
      await connection.execute(
        `UPDATE user_vehicles
         SET created_at = NOW()
         WHERE user_id = ? AND vehicle_id = ?`,
        [userId, vehicle.id]
      )
    }
  }
}

async function releaseBindingsIfUserInactive(connection, customerId, userId) {
  const [users] = await connection.execute(
    `SELECT id, role, status FROM users WHERE id = ? AND customer_id = ? LIMIT 1`,
    [userId, customerId]
  )
  const user = users[0]
  if (!user) throw httpError(404, '用户不存在或无权管理')
  if (user.role === 'user' && user.status === 'active') return

  await clearUserHenhouseAssignments(connection, customerId, userId)
  await connection.execute(
    `DELETE uv FROM user_vehicles uv
     JOIN users u ON u.id = uv.user_id
     WHERE uv.user_id = ? AND u.customer_id = ?`,
    [userId, customerId]
  )
}

async function releaseInactiveVehicleBindings(connection, customerId, vehicleIds) {
  if (!vehicleIds.length) return
  await clearInactiveUserHenhouseAssignments(connection, customerId, vehicleIds)
  await connection.execute(
    `DELETE uv FROM user_vehicles uv
     JOIN users u ON u.id = uv.user_id
     WHERE u.customer_id = ?
       AND uv.vehicle_id IN (${vehicleIds.map(() => '?').join(',')})
       AND (u.status != 'active' OR u.role != 'user')`,
    [customerId, ...vehicleIds]
  )
}

async function clearUserHenhouseAssignments(connection, customerId, userId, keepVehicleIds = []) {
  const keepIds = Array.isArray(keepVehicleIds) ? keepVehicleIds.filter(Boolean) : []
  const keepSql = keepIds.length ? ` AND v.id NOT IN (${keepIds.map(() => '?').join(',')})` : ''
  await connection.execute(
    `UPDATE vehicles v
     JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
     JOIN henhouses h ON h.id = v.henhouse_id AND h.user_id = ? AND h.customer_id = ?
     SET v.henhouse_id = NULL
     WHERE v.customer_id = ?${keepSql}`,
    [userId, userId, customerId, customerId, ...keepIds]
  )
}

async function clearInactiveUserHenhouseAssignments(connection, customerId, vehicleIds) {
  if (!vehicleIds.length) return
  await connection.execute(
    `UPDATE vehicles v
     JOIN user_vehicles uv ON uv.vehicle_id = v.id
     JOIN users u ON u.id = uv.user_id AND u.customer_id = ?
     JOIN henhouses h ON h.id = v.henhouse_id AND h.user_id = uv.user_id AND h.customer_id = ?
     SET v.henhouse_id = NULL
     WHERE v.customer_id = ?
       AND uv.vehicle_id IN (${vehicleIds.map(() => '?').join(',')})
       AND (u.status != 'active' OR u.role != 'user')`,
    [customerId, customerId, customerId, ...vehicleIds]
  )
}

function toClientDepositRefundRequest(row) {
  return {
    id: row.id,
    vehicleId: row.vehicle_id,
    vehicleName: row.vehicle_name || row.vehicle_id,
    vehicleSn: row.vehicle_sn || '',
    userId: row.user_id,
    userName: row.requester_display_name || row.requester_username || row.user_id,
    username: row.requester_username || '',
    amountCents: Number(row.amount_cents || 0),
    status: row.status,
    reviewerName: row.reviewer_display_name || row.reviewer_username || '',
    reviewRemark: row.review_remark || '',
    requestedAt: row.requested_at,
    reviewedAt: row.reviewed_at
  }
}

function toClientAdminDeposit(row) {
  const amountCents = Number(row.amount_cents || 0)
  const paidCents = row.status === 'paid' ? Number(row.paid_cents || 0) : 0
  let status = row.status || 'unconfigured'
  if (amountCents <= 0 && status !== 'unconfigured') status = 'waived'
  return {
    vehicleId: row.vehicle_id,
    vehicleName: row.vehicle_name || row.vehicle_id,
    vehicleSn: row.vehicle_sn || '',
    vehicleStatus: row.vehicle_status,
    userId: row.bound_user_id || '',
    userName: row.bound_user_display_name || row.bound_username || '',
    username: row.bound_username || '',
    amountCents,
    paidCents,
    status,
    paidAt: row.paid_at,
    refundedAt: row.refunded_at,
    remark: row.remark || '',
    updatedAt: row.updated_at,
    refundRequest: row.refund_request_id
      ? {
          id: row.refund_request_id,
          amountCents: Number(row.refund_request_amount_cents || 0),
          requestedAt: row.refund_requested_at,
          status: 'pending'
        }
      : null
  }
}

function toClientAdminDepositStats(row) {
  return {
    vehicleCount: Number(row.vehicle_count || 0),
    totalAmountCents: Number(row.total_amount_cents || 0),
    paidAmountCents: Number(row.paid_amount_cents || 0),
    unpaidCount: Number(row.unpaid_count || 0),
    paidCount: Number(row.paid_count || 0),
    refundedCount: Number(row.refunded_count || 0),
    waivedCount: Number(row.waived_count || 0),
    pendingRefundCount: Number(row.pending_refund_count || 0)
  }
}

function parseJsonArray(value) {
  if (Array.isArray(value)) return value
  if (!value) return []
  try {
    return JSON.parse(value)
  } catch {
    return []
  }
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
