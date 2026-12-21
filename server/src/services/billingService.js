import { query, withTransaction } from '../db.js'
import { httpError } from '../utils/httpError.js'
import { buildOrderNo, nextOrderNo, ORDER_PREFIX } from './orderService.js'
import { AUTOMATIC_EVENT_TYPES } from './automaticMessageService.js'
import { createAutomaticUserMessage, createConnectionExecutor } from './messageService.js'

const DAY_MS = 24 * 60 * 60 * 1000

function pad(value) {
  return String(value).padStart(2, '0')
}

function formatPeriodKey(value) {
  const date = new Date(value)
  return [
    date.getFullYear(),
    pad(date.getMonth() + 1),
    pad(date.getDate()),
    pad(date.getHours()),
    pad(date.getMinutes()),
    pad(date.getSeconds())
  ].join('')
}

export function buildBillingOrderNo(createdAt, dailySequence) {
  return buildOrderNo(ORDER_PREFIX.billing, createdAt, dailySequence)
}

function parsePeriodKey(value) {
  const text = String(value || '')
  if (/^\d{14}$/.test(text)) {
    return new Date(
      Number(text.slice(0, 4)),
      Number(text.slice(4, 6)) - 1,
      Number(text.slice(6, 8)),
      Number(text.slice(8, 10)),
      Number(text.slice(10, 12)),
      Number(text.slice(12, 14))
    )
  }
  if (/^\d{4}-\d{2}-\d{2}$/.test(text)) {
    return new Date(`${text}T00:00:00`)
  }
  if (/^\d{4}-\d{2}$/.test(text)) {
    return new Date(`${text}-01T00:00:00`)
  }
  return null
}

export function formatMoney(cents) {
  return (Number(cents || 0) / 100).toFixed(2)
}

export function formatBillingPeriod(mode, periodKey) {
  const date = parsePeriodKey(periodKey)
  if (!date) return String(periodKey || '-')
  const dateText = `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`
  if (mode === 'month') return dateText.slice(0, 7)
  return dateText
}

export function billingModeText(mode) {
  return mode === 'month' ? '按月扣费' : '按天扣费'
}

export function buildBillingSource(row) {
  if (!row?.vehicle_id) return null
  const mode = row.mode || 'day'
  const periodLabel = formatBillingPeriod(mode, row.period_key)
  const vehicleName = row.vehicle_name || row.vehicle_id
  return {
    vehicleId: row.vehicle_id,
    vehicleName,
    vehicleSn: row.vehicle_sn || '',
    mode,
    modeText: billingModeText(mode),
    periodKey: row.period_key || '',
    orderNo: row.order_no || '',
    periodLabel,
    amountCents: Number(row.amount_cents || 0),
    status: row.status || '',
    text: `${vehicleName} · ${billingModeText(mode)} · ${periodLabel}`
  }
}

export function buildNextBillingInfo(row = {}, now = new Date()) {
  const mode = 'day'
  const amountCents = Number(row.amount_cents ?? row.billing_amount_cents ?? row.billingAmountCents ?? 0)
  const balanceCents = Number(row.balance_cents ?? row.balanceCents ?? 0)
  const bindingStartedAt = row.binding_started_at ?? row.bindingStartedAt ?? null
  const billingUpdatedAt = row.billing_updated_at ?? row.billingUpdatedAt ?? null
  const leaseExpiresAt = row.lease_expires_at ?? row.leaseExpiresAt ?? null
  const depositPaidAt = row.deposit_paid_at ?? row.depositPaidAt ?? null
  const depositBlocked = Boolean(row.deposit_blocked ?? row.depositBlocked)
  const enabledRaw = row.enabled ?? row.billing_enabled ?? row.billingEnabled
  const enabled = enabledRaw === undefined || enabledRaw === null ? true : Number(enabledRaw) === 1

  const disabledState = {
    bindingStartedAt,
    leaseExpiresAt,
    nextBillingAt: null,
    nextBillingAmountCents: 0,
    nextBillingInsufficient: false
  }
  if (!enabled || amountCents <= 0 || depositBlocked) return disabledState

  const billingStart = effectiveBillingStart(bindingStartedAt, billingUpdatedAt, depositPaidAt)
  if (!billingStart) return disabledState

  const lastPeriodAt = parsePeriodKey(row.last_period_key ?? row.lastPeriodKey)
  const nextByRecord = lastPeriodAt ? addBillingInterval(mode, lastPeriodAt, 1) : null
  const nextBillingAt = maxDate(nextByRecord || billingStart, billingStart)
  const leaseEnd = parseDateValue(leaseExpiresAt)
  if (leaseEnd && nextBillingAt > leaseEnd) return disabledState

  return {
    bindingStartedAt,
    leaseExpiresAt,
    nextBillingAt,
    nextBillingAmountCents: amountCents,
    nextBillingInsufficient: balanceCents < amountCents
  }
}

function billingRecordRemark(vehicleId, mode, periodKey) {
  return `vehicle ${vehicleId} ${mode} ${periodKey}`
}

export async function runScheduledBilling(now = new Date()) {
  return runBillingForDueBindings(now)
}

export async function runBillingForUser(userId, customerId, now = new Date()) {
  return runBillingForDueBindings(now, { userId, customerId })
}

async function runBillingForDueBindings(now = new Date(), filters = {}) {
  let paid = 0
  let overdue = 0
  const affectedVehicleIds = new Set()
  const orderNos = []
  const params = []
  let filterSql = ''

  if (filters.userId) {
    filterSql += ' AND uv.user_id = ?'
    params.push(filters.userId)
  }
  if (filters.customerId) {
    filterSql += ' AND v.customer_id = ?'
    params.push(filters.customerId)
  }

  const candidates = await query(
    `SELECT v.id AS vehicle_id, v.name AS vehicle_name, v.sn AS vehicle_sn,
            v.customer_id, uv.user_id,
            uv.created_at AS binding_started_at,
            uv.lease_expires_at AS lease_expires_at,
            'day' AS mode, b.amount_cents, b.updated_at AS billing_updated_at,
            d.paid_at AS deposit_paid_at,
            r.last_period_key
     FROM vehicles v
    JOIN vehicle_billing_settings b ON b.vehicle_id = v.id
    JOIN user_vehicles uv ON uv.vehicle_id = v.id
    JOIN users u ON u.id = uv.user_id AND u.role = 'user' AND u.status = 'active'
    LEFT JOIN vehicle_deposits d ON d.vehicle_id = v.id AND d.customer_id = v.customer_id
     LEFT JOIN (
       SELECT vehicle_id, mode, MAX(period_key) AS last_period_key
       FROM vehicle_billing_records
       GROUP BY vehicle_id, mode
     ) r ON r.vehicle_id = v.id AND r.mode = 'day'
     WHERE v.status != 'disabled'
       AND b.enabled = 1
       AND b.amount_cents > 0
       AND (
         d.vehicle_id IS NULL
         OR d.amount_cents <= 0
         OR (d.status = 'paid' AND d.paid_cents >= d.amount_cents)
       )
       AND NOT EXISTS (
         SELECT 1
         FROM vehicle_billing_records pending
         WHERE pending.customer_id = v.customer_id
           AND pending.vehicle_id = v.id
           AND pending.user_id = uv.user_id
           AND pending.status = 'overdue'
         LIMIT 1
       )
       ${filterSql}`,
    params
  )

  for (const row of candidates) {
    const periods = getDueBillingPeriods(
      row.mode,
      row.binding_started_at,
      now,
      row.last_period_key,
      row.billing_updated_at,
      row.lease_expires_at,
      row.deposit_paid_at
    )
    for (const period of periods) {
      const result = await billVehiclePeriod(row, period)
      if (result.status === 'paid') {
        paid += 1
        affectedVehicleIds.add(row.vehicle_id)
        orderNos.push(result.orderNo)
      }
      if (result.status === 'overdue') {
        overdue += 1
        affectedVehicleIds.add(row.vehicle_id)
        orderNos.push(result.orderNo)
        break
      }
      if (result.status === 'has_overdue') break
    }
  }

  return {
    skipped: paid === 0 && overdue === 0,
    paid,
    overdue,
    orderNos,
    vehicleIds: [...affectedVehicleIds]
  }
}

export function getDueBillingPeriods(mode, bindingStartedAt, now, lastPeriodKey, billingUpdatedAt, leaseExpiresAt = null, depositPaidAt = null) {
  mode = 'day'
  const bindingStart = effectiveBillingStart(bindingStartedAt, billingUpdatedAt, depositPaidAt)
  const leaseEnd = parseDateValue(leaseExpiresAt)
  const current = leaseEnd ? minDate(new Date(now), leaseEnd) : new Date(now)
  if (!bindingStart || bindingStart > current) return []

  const lastPeriodAt = parsePeriodKey(lastPeriodKey)
  const start = maxDate(lastPeriodAt ? addBillingInterval(mode, lastPeriodAt, 1) : bindingStart, bindingStart)
  if (start > current) return []

  const count = mode === 'month'
    ? countDueMonths(start, current)
    : Math.floor((current.getTime() - start.getTime()) / DAY_MS)

  return Array.from({ length: count + 1 }, (_, index) => {
    const dueAt = addBillingInterval(mode, start, index)
    return { periodKey: formatPeriodKey(dueAt), dueAt }
  })
}

function effectiveBillingStart(bindingStartedAt, billingUpdatedAt, depositPaidAt = null) {
  const bindingStart = new Date(bindingStartedAt)
  if (Number.isNaN(bindingStart.getTime())) return null

  let start = bindingStart
  const settingUpdatedAt = new Date(billingUpdatedAt)
  if (!Number.isNaN(settingUpdatedAt.getTime()) && settingUpdatedAt > bindingStart) {
    start = settingUpdatedAt
  }
  const depositPaidDate = new Date(depositPaidAt)
  if (!Number.isNaN(depositPaidDate.getTime()) && depositPaidDate > start) {
    start = depositPaidDate
  }
  return start
}

function maxDate(a, b) {
  return a > b ? a : b
}

function minDate(a, b) {
  return a < b ? a : b
}

function parseDateValue(value) {
  if (!value) return null
  const date = new Date(value)
  return Number.isNaN(date.getTime()) ? null : date
}

function addBillingInterval(mode, date, count) {
  return mode === 'month'
    ? addMonths(date, count)
    : new Date(new Date(date).getTime() + count * DAY_MS)
}

function countDueMonths(start, now) {
  let months = (now.getFullYear() - start.getFullYear()) * 12 + now.getMonth() - start.getMonth()
  if (addMonths(start, months) > now) months -= 1
  return Math.max(0, months)
}

function addMonths(value, count) {
  const date = new Date(value)
  const day = date.getDate()
  date.setDate(1)
  date.setMonth(date.getMonth() + count)
  date.setDate(Math.min(day, daysInMonth(date.getFullYear(), date.getMonth())))
  return date
}

function daysInMonth(year, monthIndex) {
  return new Date(year, monthIndex + 1, 0).getDate()
}

async function billVehiclePeriod(row, period) {
  return withTransaction(async (connection) => {
    const execute = createConnectionExecutor(connection)
    const periodKey = period.periodKey
    const [overdueRecords] = await connection.execute(
      `SELECT id FROM vehicle_billing_records
       WHERE customer_id = ?
         AND vehicle_id = ?
         AND user_id = ?
         AND status = 'overdue'
       LIMIT 1`,
      [row.customer_id, row.vehicle_id, row.user_id]
    )
    if (overdueRecords.length > 0) return { status: 'has_overdue' }

    const [records] = await connection.execute(
      `SELECT id, status FROM vehicle_billing_records
       WHERE vehicle_id = ? AND mode = ? AND period_key = ?
       LIMIT 1`,
      [row.vehicle_id, row.mode, periodKey]
    )
    if (records.length > 0) return { status: 'exists' }

    const [users] = await connection.execute(
      `SELECT balance_cents FROM users
       WHERE id = ? AND customer_id = ? AND status = 'active'
       LIMIT 1 FOR UPDATE`,
      [row.user_id, row.customer_id]
    )
    const user = users[0]
    if (!user) return { status: 'missing_user' }

    const amount = Number(row.amount_cents || 0)
    const balance = Number(user.balance_cents || 0)
    if (balance >= amount) {
      const nextBalance = balance - amount
      const orderNo = await nextOrderNo(connection, ORDER_PREFIX.billing, period.dueAt)
      await connection.execute(
        `UPDATE users SET balance_cents = ? WHERE id = ? AND customer_id = ?`,
        [nextBalance, row.user_id, row.customer_id]
      )
      const [billingRecord] = await connection.execute(
        `INSERT INTO vehicle_billing_records
         (customer_id, vehicle_id, user_id, mode, period_key, order_no, amount_cents, status, paid_at, created_at)
         VALUES (?, ?, ?, ?, ?, ?, ?, 'paid', NOW(), ?)`,
        [row.customer_id, row.vehicle_id, row.user_id, row.mode, periodKey, orderNo, amount, period.dueAt]
      )
      await connection.execute(
        `INSERT INTO account_transactions
         (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
         VALUES (?, ?, ?, 'deduct', ?, ?, ?, ?)`,
        [
          row.customer_id,
          row.user_id,
          orderNo,
          `车辆自动扣费：${row.vehicle_name || row.vehicle_sn || '小车'}`,
          -amount,
          nextBalance,
          billingRecordRemark(row.vehicle_id, row.mode, periodKey)
        ]
      )
      await createAutomaticUserMessage({
        customerId: row.customer_id,
        userId: row.user_id,
        vehicleId: row.vehicle_id,
        eventType: AUTOMATIC_EVENT_TYPES.billingPaid,
        eventKey: orderNo,
        level: 'info',
        title: '自动扣费成功',
        content: `${row.vehicle_name || row.vehicle_sn || '小车'}日常费用 ¥${formatMoney(amount)} 已扣除，订单号 ${orderNo}。`
      }, execute)
      return { status: 'paid', orderNo, billingRecordId: billingRecord.insertId }
    }

    const orderNo = await nextOrderNo(connection, ORDER_PREFIX.billing, period.dueAt)
    const [billingRecord] = await connection.execute(
      `INSERT INTO vehicle_billing_records
       (customer_id, vehicle_id, user_id, mode, period_key, order_no, amount_cents, status, created_at)
       VALUES (?, ?, ?, ?, ?, ?, ?, 'overdue', ?)`,
      [row.customer_id, row.vehicle_id, row.user_id, row.mode, periodKey, orderNo, amount, period.dueAt]
    )
    await createAutomaticUserMessage({
      customerId: row.customer_id,
      userId: row.user_id,
      vehicleId: row.vehicle_id,
      eventType: AUTOMATIC_EVENT_TYPES.balanceInsufficient,
      eventKey: orderNo,
      level: 'warn',
      title: '余额不足',
      content: `${row.vehicle_name || row.vehicle_sn || '小车'}日常费用 ¥${formatMoney(amount)} 扣费失败，请及时充值。订单号 ${orderNo}。`
    }, execute)
    return { status: 'overdue', orderNo, billingRecordId: billingRecord.insertId }
  })
}

export async function settleOverdueForUser(userId, customerId) {
  let settled = 0
  const affectedVehicleIds = new Set()
  const orderNos = []

  while (true) {
    const didSettle = await withTransaction(async (connection) => {
      const execute = createConnectionExecutor(connection)
      const [records] = await connection.execute(
        `SELECT r.id, r.vehicle_id, r.mode, r.period_key, r.order_no, r.amount_cents,
                r.created_at,
                v.name AS vehicle_name
         FROM vehicle_billing_records r
         JOIN vehicles v ON v.id = r.vehicle_id
         WHERE r.user_id = ? AND r.customer_id = ? AND r.status = 'overdue'
         ORDER BY r.created_at ASC, r.id ASC
         LIMIT 1 FOR UPDATE`,
        [userId, customerId]
      )
      const record = records[0]
      if (!record) return false

      const [users] = await connection.execute(
        `SELECT balance_cents FROM users
         WHERE id = ? AND customer_id = ? AND status = 'active'
         LIMIT 1 FOR UPDATE`,
        [userId, customerId]
      )
      const user = users[0]
      if (!user || Number(user.balance_cents || 0) < Number(record.amount_cents || 0)) {
        return false
      }

      const amount = Number(record.amount_cents || 0)
      const nextBalance = Number(user.balance_cents || 0) - amount
      const orderNo = record.order_no || await nextOrderNo(
        connection,
        ORDER_PREFIX.billing,
        record.created_at
      )
      await connection.execute(
        `UPDATE users SET balance_cents = ? WHERE id = ? AND customer_id = ?`,
        [nextBalance, userId, customerId]
      )
      await connection.execute(
        `UPDATE vehicle_billing_records
         SET status = 'paid', paid_at = NOW(), order_no = ?
         WHERE id = ?`,
        [orderNo, record.id]
      )
      await connection.execute(
        `INSERT INTO account_transactions
         (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
         VALUES (?, ?, ?, 'deduct', ?, ?, ?, ?)`,
        [
          customerId,
          userId,
          orderNo,
          `欠费补扣：${record.vehicle_name || record.vehicle_sn || '小车'}`,
          -amount,
          nextBalance,
          billingRecordRemark(record.vehicle_id, record.mode, record.period_key)
        ]
      )
      await createAutomaticUserMessage({
        customerId,
        userId,
        vehicleId: record.vehicle_id,
        eventType: AUTOMATIC_EVENT_TYPES.overdueSettled,
        eventKey: orderNo,
        level: 'info',
        title: '欠费补扣成功',
        content: `${record.vehicle_name || record.vehicle_sn || '小车'}欠费 ¥${formatMoney(amount)} 已补扣，订单号 ${orderNo}。`
      }, execute)
      return { vehicleId: record.vehicle_id, orderNo }
    })

    if (!didSettle) break
    affectedVehicleIds.add(didSettle.vehicleId)
    orderNos.push(didSettle.orderNo)
    settled += 1
  }

  return { settled, orderNos, vehicleIds: [...affectedVehicleIds] }
}

export async function fetchOverdueItemsForUser(userId, customerId, isAdmin) {
  return fetchOverdueItems('r.user_id = ? AND r.customer_id = ?', [userId, customerId], isAdmin)
}

export async function fetchOverdueItemsForVehicle(vehicleId, filters = {}) {
  const { whereSql, params } = buildVehicleOverdueFilter([vehicleId], filters)
  return fetchOverdueItems(whereSql, params, !filters.userId)
}

async function fetchOverdueItems(whereSql, params, isAdmin) {
  const rows = await query(
    `SELECT r.id, r.vehicle_id, r.mode, r.period_key, r.order_no, r.amount_cents,
            r.status, r.created_at, v.public_id, v.name AS vehicle_name, v.sn AS vehicle_sn
     FROM vehicle_billing_records r
     JOIN vehicles v ON v.id = r.vehicle_id
     WHERE r.status = 'overdue' AND ${whereSql}
     ORDER BY r.created_at ASC, r.id ASC`,
    params
  )

  return rows.map((row) => ({
    id: row.id,
    ...buildBillingSource({ ...row, vehicle_id: isAdmin ? row.vehicle_id : row.public_id }),
    createdAt: row.created_at
  }))
}

export async function clearOverdueForUser(userId, customerId, adminUsername = '') {
  return withTransaction(async (connection) => {
    const [users] = await connection.execute(
      `SELECT id, balance_cents
       FROM users
       WHERE id = ? AND customer_id = ?
       LIMIT 1`,
      [userId, customerId]
    )
    const user = users[0]
    if (!user) {
      throw httpError(404, '用户不存在或无权管理')
    }

    const [records] = await connection.execute(
      `SELECT id, vehicle_id, amount_cents
       FROM vehicle_billing_records
       WHERE user_id = ? AND customer_id = ? AND status = 'overdue'
       FOR UPDATE`,
      [userId, customerId]
    )
    if (records.length === 0) {
      return { cleared: 0, clearedCents: 0, vehicleIds: [] }
    }

    const clearedCents = records.reduce((sum, row) => sum + Number(row.amount_cents || 0), 0)
    const affectedVehicleIds = [...new Set(records.map((row) => row.vehicle_id).filter(Boolean))]
    const orderNo = await nextOrderNo(connection, ORDER_PREFIX.adjustment)
    const [result] = await connection.execute(
      `UPDATE vehicle_billing_records
       SET status = 'paid', paid_at = NOW()
       WHERE user_id = ? AND customer_id = ? AND status = 'overdue'`,
      [userId, customerId]
    )
    await connection.execute(
      `INSERT INTO account_transactions
       (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
       VALUES (?, ?, ?, 'adjust', '管理员清空欠费', 0, ?, ?)`,
      [
        customerId,
        userId,
        orderNo,
        Number(user.balance_cents || 0),
        `管理员 ${adminUsername || '-'} 清空欠费 ${result.affectedRows} 笔，合计 ¥${formatMoney(clearedCents)}`
      ]
    )

    return {
      cleared: Number(result.affectedRows || 0),
      clearedCents,
      orderNo,
      vehicleIds: affectedVehicleIds
    }
  })
}

export async function fetchOverdueByVehicle(vehicleIds, filters = {}) {
  if (!Array.isArray(vehicleIds) || vehicleIds.length === 0) return new Map()
  const { whereSql, params } = buildVehicleOverdueFilter(vehicleIds, filters, 'vehicle_id')

  const rows = await query(
    `SELECT vehicle_id, SUM(amount_cents) AS overdue_cents, COUNT(*) AS overdue_count
     FROM vehicle_billing_records
     WHERE status = 'overdue'
       AND ${whereSql}
     GROUP BY vehicle_id`,
    params
  )
  const map = new Map()
  rows.forEach((row) => {
    const overdueCents = Number(row.overdue_cents || 0)
    map.set(row.vehicle_id, {
      billingStatus: overdueCents > 0 ? 'overdue' : 'normal',
      billingBlocked: overdueCents > 0,
      overdueCents,
      overdueCount: Number(row.overdue_count || 0),
      billingReason: overdueCents > 0 ? '欠费暂停' : '',
      billingMessage: overdueCents > 0
        ? `\u8f66\u8f86\u6b20\u8d39 \u00a5${formatMoney(overdueCents)}\uff0c\u5df2\u6682\u505c\u4f7f\u7528`
        : ''
    })
  })
  return map
}

export function normalizeBillingState(vehicleId, overdueMap) {
  return overdueMap.get(vehicleId) || {
    billingStatus: 'normal',
    billingBlocked: false,
    overdueCents: 0,
    overdueCount: 0,
    billingReason: '',
    billingMessage: ''
  }
}

export async function isVehicleBillingBlocked(vehicleId, filters = {}) {
  const overdueMap = await fetchOverdueByVehicle([vehicleId], filters)
  return normalizeBillingState(vehicleId, overdueMap)
}

export function buildVehicleOverdueFilter(vehicleIds, filters = {}, columnName = 'r.vehicle_id') {
  const params = [...vehicleIds]
  const clauses = [`${columnName} IN (${vehicleIds.map(() => '?').join(',')})`]
  const prefix = columnName.includes('.') ? columnName.slice(0, columnName.lastIndexOf('.') + 1) : ''
  if (filters.userId) {
    clauses.push(`${prefix}user_id = ?`)
    params.push(filters.userId)
  }
  if (filters.customerId) {
    clauses.push(`${prefix}customer_id = ?`)
    params.push(filters.customerId)
  }
  return {
    whereSql: clauses.join(' AND '),
    params
  }
}

export async function reconcileUserBilling(userId, customerId) {
  const settlement = await settleOverdueForUser(userId, customerId)
  const billing = await runBillingForUser(userId, customerId)
  return {
    vehicleIds: [...settlement.vehicleIds, ...billing.vehicleIds],
    result: summarizeBillingChanges(settlement, billing)
  }
}

export function summarizeBillingChanges(settleResult = {}, billingResult = {}) {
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

export async function setUserBalance(actor, userId, nextBalance) {
  return withTransaction(async (connection) => {
    const [users] = await connection.execute(
      `SELECT id, customer_id, balance_cents
       FROM users
       WHERE id = ? AND customer_id = ?
       LIMIT 1 FOR UPDATE`,
      [userId, actor.customer_id]
    )
    const target = users[0]
    if (!target) throw httpError(404, '用户不存在或无权管理')

    const diff = nextBalance - Number(target.balance_cents || 0)
    const transactionOrderNo = await nextOrderNo(connection, ORDER_PREFIX.adjustment)
    await connection.execute(
      `UPDATE users SET balance_cents = ? WHERE id = ? AND customer_id = ?`,
      [nextBalance, userId, actor.customer_id]
    )
    await connection.execute(
      `INSERT INTO account_transactions
       (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
       VALUES (?, ?, ?, 'adjust', '管理员调整余额', ?, ?, ?)`,
      [actor.customer_id, userId, transactionOrderNo, diff, nextBalance, `管理员 ${actor.username} 设置余额`]
    )
    return transactionOrderNo
  })
}

export async function adjustUserBalance(actor, userId, amountCents, direction) {
  if (!Number.isInteger(amountCents) || amountCents <= 0) throw httpError(400, '金额不合法')
  return withTransaction(async (connection) => {
    const [users] = await connection.execute(
      `SELECT id, customer_id, balance_cents FROM users
       WHERE id = ? AND customer_id = ? LIMIT 1 FOR UPDATE`,
      [userId, actor.customer_id]
    )
    const target = users[0]
    if (!target) throw httpError(404, '用户不存在或无权管理')
    const currentBalance = Number(target.balance_cents || 0)
    const diff = direction === 'recharge' ? amountCents : -amountCents
    const nextBalance = currentBalance + diff
    if (nextBalance < 0) throw httpError(400, '用户余额不足，无法扣费')
    const orderNo = await nextOrderNo(connection, direction === 'recharge' ? ORDER_PREFIX.recharge : ORDER_PREFIX.adjustment)
    await connection.execute(
      `UPDATE users SET balance_cents = ? WHERE id = ? AND customer_id = ?`,
      [nextBalance, userId, actor.customer_id]
    )
    await connection.execute(
      `INSERT INTO account_transactions
       (customer_id, user_id, order_no, type, title, amount_cents, balance_after_cents, remark)
       VALUES (?, ?, ?, ?, ?, ?, ?, ?)`,
      [
        actor.customer_id,
        userId,
        orderNo,
        direction === 'recharge' ? 'recharge' : 'deduct',
        direction === 'recharge' ? '管理员充值' : '管理员扣费',
        diff,
        nextBalance,
        `管理员 ${actor.username} ${direction === 'recharge' ? '充值' : '扣费'}`
      ]
    )
    return orderNo
  })
}

export async function saveVehicleBillingSettings(customerId, vehicleId, amount, enabled) {
  const mode = 'day'
  const vehicles = await query(
    `SELECT id FROM vehicles WHERE id = ? AND customer_id = ? LIMIT 1`,
    [vehicleId, customerId]
  )
  if (vehicles.length === 0) {
    throw httpError(404, '车辆不存在或无权管理')
  }

  await query(
    `INSERT INTO vehicle_billing_settings (vehicle_id, mode, amount_cents, enabled)
     VALUES (?, ?, ?, ?)
     ON DUPLICATE KEY UPDATE
       mode = VALUES(mode),
       amount_cents = VALUES(amount_cents),
       enabled = VALUES(enabled)`,
    [vehicleId, mode, amount, enabled ? 1 : 0]
  )
}
