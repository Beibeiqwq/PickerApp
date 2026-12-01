import { query } from '../db.js'
import { formatMoney } from './billingService.js'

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
