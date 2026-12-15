import { query, withTransaction } from '../db.js'
import { formatMoney } from './billingService.js'
import { httpError } from '../utils/httpError.js'
import {
  createAutomaticUserMessage,
  createConnectionExecutor,
  createDepositRefundRequestMessages
} from './messageService.js'
import { nextOrderNo, ORDER_PREFIX } from './orderService.js'

const DEPOSIT_BLOCKED_REASON = '押金未缴'

export async function fetchDepositStates(vehicleIds = [], { customerId } = {}) {
  const ids = [...new Set((vehicleIds || []).filter(Boolean))]
  const states = new Map(ids.map((id) => [id, createDepositState({ vehicle_id: id })]))
  if (ids.length === 0 || !customerId) return states

  const placeholders = ids.map(() => '?').join(',')
  const rows = await query(
    `SELECT vehicle_id, amount_cents, paid_cents, status, paid_at, refunded_at, remark, updated_at
     FROM vehicle_deposits
     WHERE customer_id = ? AND vehicle_id IN (${placeholders})`,
    [customerId, ...ids]
  )

  rows.forEach((row) => {
    states.set(row.vehicle_id, createDepositState(row))
  })
  return states
}

export async function getVehicleDepositState(vehicleId, { customerId } = {}) {
  const states = await fetchDepositStates([vehicleId], { customerId })
  return states.get(vehicleId) || createDepositState({ vehicle_id: vehicleId })
}

export function createDepositBlockedStatus(vehicleId, depositState = {}) {
  return {
    vehicleId,
    connected: false,
    updatedAt: '-',
    overall: { level: 'ERROR', text: depositState.depositReason || DEPOSIT_BLOCKED_REASON },
    battery: { percent: null, level: 'UNKNOWN' },
    devices: [],
    arm: {
      serviceAvailable: false,
      level: 'UNKNOWN',
      normal: false,
      faulty: false,
      mainArmCount: 7,
      fault: { names: [], faultBits: 0 },
      mainArms: [],
      peripherals: [],
      isArmNormal: false,
      isArmFaulty: false,
      armName: '-',
      faultBits: 0,
      details: []
    },
    route: {
      enabled: false,
      actionServerAvailable: false,
      state: 'DEPOSIT_BLOCKED',
      stage: '-',
      message: depositState.depositMessage || '',
      lastNodeId: 0,
      nextNodeId: 0,
      currentEdgeId: 0,
      rerouted: false
    },
    ...depositState
  }
}

function createDepositState(row = {}) {
  const amountCents = Number(row.amount_cents || 0)
  const rawPaidCents = Number(row.paid_cents || 0)
  const reusablePaidCents = row.status === 'paid' ? rawPaidCents : 0
  const pendingCents = Math.max(0, amountCents - reusablePaidCents)
  const rawStatus = row.status || 'unpaid'
  const status = amountCents <= 0 ? 'waived' : (rawStatus === 'waived' ? 'unpaid' : rawStatus)
  const depositBlocked = amountCents > 0 && status !== 'waived' && (status !== 'paid' || pendingCents > 0)
  const depositPendingCents = Math.max(0, amountCents - reusablePaidCents)

  return {
    depositAmountCents: amountCents,
    depositPaidCents: reusablePaidCents,
    depositPendingCents,
    depositStatus: depositBlocked ? 'unpaid' : status,
    depositPaidAt: row.paid_at || null,
    depositRemark: row.remark || '',
    depositBlocked,
    depositReason: depositBlocked ? DEPOSIT_BLOCKED_REASON : '',
    depositMessage: depositBlocked
      ? `车辆押金 ¥${formatMoney(depositPendingCents)} 未缴纳，已暂停使用`
      : ''
  }
}

export async function payVehicleDeposit(actor, vehicleRef) {
  return withTransaction(async (connection) => {
    const vehicle = await lockAssignedDepositVehicle(connection, actor, vehicleRef)

    const [deposits] = await connection.execute(
      `SELECT amount_cents, paid_cents, status, paid_at, refunded_at, remark, updated_at
       FROM vehicle_deposits
       WHERE vehicle_id = ? AND customer_id = ?
       LIMIT 1
       FOR UPDATE`,
      [vehicle.vehicle_id, actor.customer_id]
    )
    const deposit = { ...vehicle, ...(deposits[0] || {}) }

    const amountCents = Number(deposit.amount_cents || 0)
    const paidCents = deposit.status === 'paid' ? Number(deposit.paid_cents || 0) : 0
    const pendingCents = Math.max(0, amountCents - paidCents)
    if (amountCents <= 0) throw httpError(400, '该车辆无需缴纳押金')
    if (deposit.status === 'paid' && pendingCents <= 0) {
      return {
        vehicleId: vehicle.vehicle_id,
        balanceCents: null,
        deposit: toClientDeposit({
          ...deposit,
          paid_cents: amountCents,
          status: 'paid'
        })
      }
    }

    const [users] = await connection.execute(
      `SELECT balance_cents
       FROM users
       WHERE id = ? AND customer_id = ? AND status = 'active'
       LIMIT 1
       FOR UPDATE`,
      [actor.id, actor.customer_id]
    )
    const user = users[0]
    if (!user) throw httpError(401, '登录已失效')

    const balanceCents = Number(user.balance_cents || 0)
    if (balanceCents < pendingCents) throw httpError(400, '余额不足，请先充值')

    const nextBalance = balanceCents - pendingCents
    const orderNo = await nextOrderNo(connection, ORDER_PREFIX.deposit)
    await connection.execute(
      `UPDATE users SET balance_cents = ? WHERE id = ? AND customer_id = ?`,
      [nextBalance, actor.id, actor.customer_id]
    )
    await connection.execute(
      `UPDATE vehicle_deposits
       SET paid_cents = amount_cents,
           status = 'paid',
           paid_at = NOW(),
           updated_at = NOW()
       WHERE vehicle_id = ? AND customer_id = ?`,
      [deposit.vehicle_id, actor.customer_id]
    )
    await connection.execute(
      `INSERT INTO account_transactions
       (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
       VALUES (?, ?, ?, 'deduct', ?, ?, ?, ?)`,
      [
        actor.customer_id,
        actor.id,
        orderNo,
        `小车押金：${deposit.vehicle_name || deposit.vehicle_sn || '小车'}`,
        -pendingCents,
        nextBalance,
        `deposit ${deposit.vehicle_id}`
      ]
    )

    return {
      vehicleId: vehicle.vehicle_id,
      balanceCents: nextBalance,
      orderNo,
      deposit: toClientDeposit({
        ...deposit,
        paid_cents: amountCents,
        status: 'paid',
        paid_at: new Date()
      })
    }
  })
}

export async function requestVehicleDepositRefund(actor, vehicleRef) {
  return withTransaction(async (connection) => {
    const vehicle = await lockAssignedDepositVehicle(connection, actor, vehicleRef)

    const [deposits] = await connection.execute(
      `SELECT amount_cents, paid_cents, status
       FROM vehicle_deposits
       WHERE vehicle_id = ? AND customer_id = ?
       LIMIT 1
       FOR UPDATE`,
      [vehicle.vehicle_id, actor.customer_id]
    )
    const deposit = deposits[0]
    const refundAmountCents = Number(deposit?.paid_cents || 0)
    if (!deposit || deposit.status !== 'paid' || refundAmountCents <= 0) {
      throw httpError(400, '当前押金不可申请退还')
    }

    const [pendingRequests] = await connection.execute(
      `SELECT id
       FROM deposit_refund_requests
       WHERE customer_id = ? AND vehicle_id = ? AND status = 'pending'
       LIMIT 1`,
      [actor.customer_id, vehicle.vehicle_id]
    )
    if (pendingRequests.length > 0) throw httpError(409, '押金退还申请正在审核中')

    const [insertResult] = await connection.execute(
      `INSERT INTO deposit_refund_requests
       (customer_id, vehicle_id, user_id, amount_cents)
       VALUES (?, ?, ?, ?)`,
      [actor.customer_id, vehicle.vehicle_id, actor.id, refundAmountCents]
    )
    const requestId = insertResult.insertId
    const execute = createConnectionExecutor(connection)
    const senderName = actor.display_name || actor.username || '用户'
    const adminDelivery = await createDepositRefundRequestMessages({
      customerId: actor.customer_id,
      senderUserId: actor.id,
      vehicleId: vehicle.vehicle_id,
      requestId,
      title: '押金退还申请',
      content: `${senderName}申请退还${vehicle.vehicle_name || vehicle.vehicle_id}押金 ¥${formatMoney(refundAmountCents)}，请审核`
    }, execute)
    if (Number(adminDelivery.affectedRows || 0) === 0) {
      throw httpError(503, '当前暂无可审核的管理员')
    }

    await createAutomaticUserMessage({
      customerId: actor.customer_id,
      userId: actor.id,
      vehicleId: vehicle.vehicle_id,
      eventType: 'deposit_refund_requested',
      eventKey: String(requestId),
      title: '已发起押金退还请求',
      content: '等待管理员审核'
    }, execute)

    return {
      id: requestId,
      vehicleId: vehicle.public_id,
      amountCents: refundAmountCents,
      status: 'pending'
    }
  })
}

export async function reviewDepositRefund(actor, requestId, action, reviewRemark) {
  return withTransaction(async (connection) => {
    const [vehicles] = await connection.execute(
      `SELECT id, name FROM vehicles
       WHERE id = (
         SELECT vehicle_id FROM deposit_refund_requests WHERE id = ? AND customer_id = ?
       ) FOR UPDATE`,
      [requestId, actor.customer_id]
    )
    const vehicle = vehicles[0]
    if (!vehicle) throw httpError(404, '押金退还申请不存在')

    const [requests] = await connection.execute(
      `SELECT id, customer_id, vehicle_id, user_id, amount_cents, status
       FROM deposit_refund_requests
       WHERE id = ? AND customer_id = ?
       LIMIT 1
       FOR UPDATE`,
      [requestId, actor.customer_id]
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
        [actor.id, reviewRemark, refundRequest.id]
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
      [actor.id, reviewRemark, refundRequest.id]
    )
    await connection.execute(
      `INSERT INTO account_transactions
       (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
       VALUES (?, ?, ?, 'adjust', ?, ?, ?, ?)`,
      [
        refundRequest.customer_id,
        refundRequest.user_id,
        orderNo,
        `押金退还：${vehicle.name || refundRequest.vehicle_id}`,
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
}

export async function configureVehicleDeposit(customerId, vehicleId, amountCents, remark) {
  return withTransaction(async (connection) => {
    const [vehicles] = await connection.execute(
      `SELECT id FROM vehicles WHERE id = ? AND customer_id = ? FOR UPDATE`,
      [vehicleId, customerId]
    )
    if (!vehicles[0]) throw httpError(404, '车辆不存在或无权管理')

    const [pendingRequests] = await connection.execute(
      `SELECT id
       FROM deposit_refund_requests
       WHERE vehicle_id = ? AND customer_id = ? AND status = 'pending'
       LIMIT 1`,
      [vehicleId, customerId]
    )
    if (pendingRequests.length > 0) {
      throw httpError(409, '该车辆存在待审核退款申请，暂不能修改押金')
    }

    const [deposits] = await connection.execute(
      `SELECT amount_cents, status FROM vehicle_deposits
       WHERE vehicle_id = ? AND customer_id = ? FOR UPDATE`,
      [vehicleId, customerId]
    )
    const deposit = deposits[0]
    if (deposit?.status === 'paid' && Number(deposit.amount_cents) !== amountCents) {
      throw httpError(409, '已缴押金金额不可直接修改，请先完成退还流程')
    }

    await connection.execute(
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
      [vehicleId, customerId, amountCents, amountCents > 0 ? 'unpaid' : 'waived', remark]
    )
  })
}

async function lockAssignedDepositVehicle(connection, actor, vehicleRef) {
  const [vehicles] = await connection.execute(
    `SELECT v.id AS vehicle_id, v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn
     FROM vehicles v
     JOIN user_vehicles uv ON uv.vehicle_id = v.id AND uv.user_id = ?
     WHERE v.public_id = ? AND v.customer_id = ? AND v.status != 'disabled'
     LIMIT 1
     FOR UPDATE`,
    [actor.id, vehicleRef, actor.customer_id]
  )
  const vehicle = vehicles[0]
  if (!vehicle) throw httpError(404, '押金车辆不存在或无权访问')
  return vehicle
}

export function toClientDeposit(row, isAdmin = false) {
  const amountCents = Number(row.amount_cents || 0)
  const rawPaidCents = Number(row.paid_cents || 0)
  const rawStatus = row.status || 'unpaid'
  const paidCents = rawStatus === 'paid' ? rawPaidCents : 0
  const pendingCents = ['refunded', 'waived'].includes(rawStatus)
    ? 0
    : Math.max(0, amountCents - paidCents)
  let status = 'unpaid'
  if (amountCents <= 0) status = 'waived'
  else if (rawStatus === 'refunded') status = 'refunded'
  else if (rawStatus === 'paid' && pendingCents <= 0) status = 'paid'
  return {
    vehicleId: isAdmin ? row.vehicle_id : row.public_id,
    vehicleName: row.vehicle_name || row.vehicle_sn || '小车',
    vehicleSn: row.vehicle_sn || '',
    amountCents,
    paidCents,
    pendingCents,
    status,
    paidAt: row.paid_at,
    refundedAt: row.refunded_at,
    refundRequest: row.refund_request_id
      ? {
          id: row.refund_request_id,
          status: row.refund_request_status,
          amountCents: Number(row.refund_request_amount_cents || 0),
          requestedAt: row.refund_requested_at
        }
      : null,
    remark: row.remark || '',
    updatedAt: row.updated_at
  }
}
