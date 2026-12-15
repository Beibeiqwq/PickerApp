import { query } from '../db.js'
import { toClientDeposit } from './depositService.js'

export async function listUserDeposits(user, vehicleId) {
  const params = []
  const refundJoinSql = user.role === 'user'
    ? `LEFT JOIN deposit_refund_requests rr
      ON rr.vehicle_id = v.id
        AND rr.customer_id = v.customer_id
        AND rr.user_id = ?
        AND rr.status = 'pending'`
    : `LEFT JOIN deposit_refund_requests rr ON 1 = 0`
  if (user.role === 'user') params.push(user.id)
  params.push(user.customer_id)
  let filterSql = ''
  if (vehicleId) {
    filterSql = ' AND v.id = ?'
    params.push(vehicleId)
  }
  if (user.role !== 'admin') {
    filterSql += ' AND EXISTS (SELECT 1 FROM user_vehicles uv WHERE uv.vehicle_id = v.id AND uv.user_id = ?)'
    params.push(user.id)
  }

  const rows = await query(
    `SELECT v.id AS vehicle_id, v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn,
            d.amount_cents, d.paid_cents, d.status, d.paid_at, d.refunded_at, d.remark, d.updated_at,
            rr.id AS refund_request_id, rr.status AS refund_request_status,
            rr.amount_cents AS refund_request_amount_cents, rr.requested_at AS refund_requested_at
     FROM vehicles v
     LEFT JOIN vehicle_deposits d ON d.vehicle_id = v.id
     ${refundJoinSql}
     WHERE v.customer_id = ? AND v.status != 'disabled'${filterSql}
     ORDER BY v.created_at DESC`,
    params
  )
  return rows.map((row) => toClientDeposit(row, user.role === 'admin'))
}

export async function listAdminDeposits(customerId, keyword, status) {
  const params = [customerId]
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
    [customerId]
  )

  return {
    items: rows.map(toClientAdminDeposit),
    stats: toClientAdminDepositStats(statsRows[0] || {})
  }
}

export async function listDepositRefunds(customerId, status, requestId) {
  const params = [customerId]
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

  return rows.map(toClientDepositRefundRequest)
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
