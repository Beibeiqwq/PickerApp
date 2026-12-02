import { query, withTransaction } from '../db.js'
import { VEHICLE_ONLINE_WINDOW_MS } from '../utils/vehicleOnline.js'
import {
  createAutomaticBoundUserMessages,
  createAutomaticUserMessage,
  createAutomaticVehicleMessages,
  createConnectionExecutor
} from './messageService.js'

const DAY_MS = 24 * 60 * 60 * 1000

export const AUTOMATIC_EVENT_TYPES = {
  vehicleOnline: 'vehicle_online',
  vehicleOffline: 'vehicle_offline',
  batteryFull: 'battery_full',
  batteryLow: 'battery_low',
  batteryCritical: 'battery_critical',
  balanceInsufficient: 'balance_insufficient',
  leaseRenewalReminder: 'lease_renewal_reminder',
  leaseExpired: 'lease_expired',
  billingPaid: 'billing_paid',
  overdueSettled: 'overdue_settled',
  faultProcessing: 'fault_processing',
  faultResolved: 'fault_resolved',
  taskStarted: 'task_started',
  taskCompleted: 'task_completed',
  taskFailed: 'task_failed'
}

export function initialBatteryState(value) {
  const percent = normalizeBatteryPercent(value)
  if (percent === null) return 'unknown'
  if (percent >= 95) return 'full'
  if (percent <= 10) return 'critical'
  if (percent <= 20) return 'low'
  return 'normal'
}

export function resolveBatteryTransition(previousState, previousValue, currentValue) {
  const percent = normalizeBatteryPercent(currentValue)
  const previousPercent = normalizeBatteryPercent(previousValue)
  if (percent === null) {
    return { state: previousState || 'unknown', eventTypes: [] }
  }
  if (previousState === 'unknown' && previousPercent === null) {
    return { state: initialBatteryState(percent), eventTypes: [] }
  }

  const wasLow = previousState === 'low' || previousState === 'critical'
  const eventTypes = []
  if (percent <= 20 && !wasLow) eventTypes.push(AUTOMATIC_EVENT_TYPES.batteryLow)
  if (percent <= 10 && previousState !== 'critical') {
    eventTypes.push(AUTOMATIC_EVENT_TYPES.batteryCritical)
  }
  if (
    percent >= 95 &&
    previousState !== 'full' &&
    previousPercent !== null &&
    previousPercent < 95
  ) {
    eventTypes.push(AUTOMATIC_EVENT_TYPES.batteryFull)
  }

  let state
  if (previousState === 'full' && percent >= 90) {
    state = 'full'
  } else if (previousState === 'critical' && percent <= 15) {
    state = 'critical'
  } else if (wasLow && percent <= 25) {
    state = percent <= 10 ? 'critical' : 'low'
  } else {
    state = initialBatteryState(percent)
  }

  return { state, eventTypes }
}

export function normalizeTaskState(status = {}) {
  const progress = status.workProgress || status.work_progress || {}
  const route = status.route || {}
  const percent = Number(progress.percent)
  if (Number.isFinite(percent) && percent >= 100) return 'completed'

  const value = String(
    progress.state || progress.status || route.state || route.status || ''
  ).trim().toUpperCase()
  if (['EXECUTING', 'RUNNING', 'ACTIVE', 'WORKING', 'IN_PROGRESS'].includes(value)) return 'running'
  if (['SUCCEEDED', 'SUCCESS', 'COMPLETED', 'COMPLETE', 'DONE', 'FINISHED'].includes(value)) return 'completed'
  if (['FAILED', 'FAILURE', 'ABORTED', 'ERROR', 'CANCELED', 'CANCELLED'].includes(value)) return 'failed'
  if (['IDLE', 'READY', 'WAITING', 'STOPPED'].includes(value)) return 'idle'
  if (Number.isFinite(percent) && percent > 0) return 'running'
  return 'unknown'
}

export function resolveTaskTransition(previousState, currentState) {
  const state = currentState || 'unknown'
  if (!previousState || previousState === 'unknown' || state === 'unknown') {
    return { state, eventTypes: [] }
  }
  if (state === previousState) return { state, eventTypes: [] }
  if (state === 'running') {
    return { state, eventTypes: [AUTOMATIC_EVENT_TYPES.taskStarted] }
  }
  if (state === 'completed') {
    return { state, eventTypes: [AUTOMATIC_EVENT_TYPES.taskCompleted] }
  }
  if (state === 'failed') {
    return { state, eventTypes: [AUTOMATIC_EVENT_TYPES.taskFailed] }
  }
  return { state, eventTypes: [] }
}

export async function processVehicleAutomaticEvents(vehicleId, status, reportedAt = new Date()) {
  const batteryPercent = normalizeBatteryPercent(status?.battery?.percent)
  const currentTaskState = normalizeTaskState(status)
  return withTransaction(async (connection) => {
    const execute = createConnectionExecutor(connection)
    const [vehicles] = await connection.execute(
      `SELECT customer_id, name, sn
       FROM vehicles
       WHERE id = ? AND status != 'disabled'
       LIMIT 1`,
      [vehicleId]
    )
    const vehicle = vehicles[0]
    if (!vehicle) return { baseline: false, eventTypes: [] }

    const [insertResult] = await connection.execute(
      `INSERT IGNORE INTO vehicle_notification_states
         (vehicle_id, online_state, battery_state, battery_percent, task_state)
       VALUES (?, 'online', ?, ?, ?)`,
      [vehicleId, initialBatteryState(batteryPercent), batteryPercent, currentTaskState]
    )
    if (insertResult.affectedRows > 0) {
      return { baseline: true, eventTypes: [] }
    }

    const [stateRows] = await connection.execute(
      `SELECT online_state, battery_state, battery_percent, task_state
       FROM vehicle_notification_states
       WHERE vehicle_id = ?
       LIMIT 1 FOR UPDATE`,
      [vehicleId]
    )
    const previous = stateRows[0]
    if (!previous) return { baseline: false, eventTypes: [] }

    const eventTypes = []
    const eventKey = buildTimedEventKey(vehicleId, reportedAt)
    if (previous.online_state === 'offline') {
      eventTypes.push(AUTOMATIC_EVENT_TYPES.vehicleOnline)
    }

    const batteryTransition = resolveBatteryTransition(
      previous.battery_state,
      previous.battery_percent,
      batteryPercent
    )
    const storedBatteryPercent = batteryPercent ?? normalizeBatteryPercent(previous.battery_percent)
    eventTypes.push(...batteryTransition.eventTypes)

    const taskTransition = resolveTaskTransition(previous.task_state, currentTaskState)
    eventTypes.push(...taskTransition.eventTypes)

    for (const eventType of eventTypes) {
      await createAutomaticVehicleMessages({
        customerId: vehicle.customer_id,
        vehicleId,
        eventType,
        eventKey,
        ...(isTaskEvent(eventType)
          ? taskEventContent(eventType, status)
          : vehicleEventContent(eventType, vehicle, batteryPercent))
      }, execute)
    }

    await connection.execute(
      `UPDATE vehicle_notification_states
       SET online_state = 'online', battery_state = ?, battery_percent = ?, task_state = ?
       WHERE vehicle_id = ?`,
      [batteryTransition.state, storedBatteryPercent, taskTransition.state, vehicleId]
    )
    return { baseline: false, eventTypes }
  })
}

export async function runOfflineVehicleScan(now = new Date()) {
  const cutoff = new Date(now.getTime() - VEHICLE_ONLINE_WINDOW_MS)
  const candidates = await query(
    `SELECT s.vehicle_id
     FROM vehicle_notification_states s
     JOIN vehicle_status_latest latest ON latest.vehicle_id = s.vehicle_id
     JOIN vehicles v ON v.id = s.vehicle_id
     WHERE s.online_state = 'online'
       AND latest.updated_at <= ?
       AND v.status != 'disabled'`,
    [cutoff]
  )

  let offline = 0
  for (const candidate of candidates) {
    const sent = await markVehicleOffline(candidate.vehicle_id, cutoff)
    if (sent) offline += 1
  }
  return { offline }
}

async function markVehicleOffline(vehicleId, cutoff) {
  return withTransaction(async (connection) => {
    const execute = createConnectionExecutor(connection)
    const [stateRows] = await connection.execute(
      `SELECT online_state
       FROM vehicle_notification_states
       WHERE vehicle_id = ?
       LIMIT 1 FOR UPDATE`,
      [vehicleId]
    )
    if (stateRows[0]?.online_state !== 'online') return false

    const [vehicleRows] = await connection.execute(
      `SELECT v.customer_id, v.name, v.sn, latest.updated_at
       FROM vehicles v
       JOIN vehicle_status_latest latest ON latest.vehicle_id = v.id
       WHERE v.id = ?
         AND v.status != 'disabled'
         AND latest.updated_at <= ?
       LIMIT 1`,
      [vehicleId, cutoff]
    )
    const vehicle = vehicleRows[0]
    if (!vehicle) return false

    await connection.execute(
      `UPDATE vehicle_notification_states
       SET online_state = 'offline'
       WHERE vehicle_id = ?`,
      [vehicleId]
    )
    await createAutomaticVehicleMessages({
      customerId: vehicle.customer_id,
      vehicleId,
      eventType: AUTOMATIC_EVENT_TYPES.vehicleOffline,
      eventKey: buildTimedEventKey(vehicleId, vehicle.updated_at),
      ...vehicleEventContent(AUTOMATIC_EVENT_TYPES.vehicleOffline, vehicle)
    }, execute)
    return true
  })
}

export async function runLeaseNotificationScan(now = new Date()) {
  const bindings = await query(
    `SELECT uv.user_id, uv.vehicle_id, uv.lease_expires_at,
            v.customer_id, v.name AS vehicle_name, v.sn AS vehicle_sn
     FROM user_vehicles uv
     JOIN users u ON u.id = uv.user_id
     JOIN vehicles v ON v.id = uv.vehicle_id
     WHERE uv.lease_expires_at IS NOT NULL
       AND u.role = 'user'
       AND u.status = 'active'
       AND v.status != 'disabled'`
  )

  let sent = 0
  for (const binding of bindings) {
    const daysRemaining = calendarDayDifference(now, binding.lease_expires_at)
    let eventType = ''
    if (daysRemaining === 3) eventType = AUTOMATIC_EVENT_TYPES.leaseRenewalReminder
    if (daysRemaining === 0) eventType = AUTOMATIC_EVENT_TYPES.leaseExpired
    if (!eventType) continue

    const leaseDate = localDateKey(binding.lease_expires_at)
    const result = await createAutomaticUserMessage({
      customerId: binding.customer_id,
      userId: binding.user_id,
      vehicleId: binding.vehicle_id,
      eventType,
      eventKey: `${binding.vehicle_id}:${binding.user_id}:${leaseDate}`,
      level: eventType === AUTOMATIC_EVENT_TYPES.leaseExpired ? 'warn' : 'info',
      title: eventType === AUTOMATIC_EVENT_TYPES.leaseExpired ? '租期今日到期' : '续费提醒',
      content: eventType === AUTOMATIC_EVENT_TYPES.leaseExpired
        ? `${binding.vehicle_name || binding.vehicle_sn}租期将于今日结束，请及时续费。`
        : `${binding.vehicle_name || binding.vehicle_sn}租期将在 3 天后结束，请及时续费。`
    })
    sent += Number(result.affectedRows || 0)
  }
  return { sent }
}

export async function createFaultStatusMessages(fault, status, execute = query) {
  const processing = status === 'processing'
  const eventType = processing
    ? AUTOMATIC_EVENT_TYPES.faultProcessing
    : AUTOMATIC_EVENT_TYPES.faultResolved
  return createAutomaticBoundUserMessages({
    customerId: fault.customer_id,
    vehicleId: fault.vehicle_id,
    faultId: fault.id,
    eventType,
    eventKey: String(fault.id),
    level: 'info',
    title: processing ? '故障处理中' : '故障已解决',
    content: processing
      ? `${fault.vehicle_name || fault.vehicle_sn}的“${fault.title}”已由管理员开始处理。`
      : `${fault.vehicle_name || fault.vehicle_sn}的“${fault.title}”已解决。`
  }, execute)
}

function vehicleEventContent(eventType, vehicle, batteryPercent = null) {
  const vehicleName = vehicle.name || vehicle.sn || '小车'
  const percentText = batteryPercent === null ? '' : `${formatBatteryPercent(batteryPercent)}%`
  const contentMap = {
    [AUTOMATIC_EVENT_TYPES.vehicleOnline]: {
      level: 'info',
      title: '小车已上线',
      content: `${vehicleName}已恢复在线并重新上报状态。`
    },
    [AUTOMATIC_EVENT_TYPES.vehicleOffline]: {
      level: 'warn',
      title: '小车已下线',
      content: `${vehicleName}超过 30 秒未上报状态，请检查设备连接。`
    },
    [AUTOMATIC_EVENT_TYPES.batteryFull]: {
      level: 'info',
      title: '充电完毕',
      content: `${vehicleName}当前电量 ${percentText}，充电已完成。`
    },
    [AUTOMATIC_EVENT_TYPES.batteryLow]: {
      level: 'warn',
      title: '电量不足',
      content: `${vehicleName}当前电量 ${percentText}，请及时充电。`
    },
    [AUTOMATIC_EVENT_TYPES.batteryCritical]: {
      level: 'danger',
      title: '电量严重不足',
      content: `${vehicleName}当前电量仅 ${percentText}，请立即充电。`
    }
  }
  return contentMap[eventType]
}

function isTaskEvent(eventType) {
  return [
    AUTOMATIC_EVENT_TYPES.taskStarted,
    AUTOMATIC_EVENT_TYPES.taskCompleted,
    AUTOMATIC_EVENT_TYPES.taskFailed
  ].includes(eventType)
}

function taskEventContent(eventType, status) {
  const progress = status?.workProgress || status?.work_progress || {}
  const route = status?.route || {}
  const rawTaskName = progress.stage || route.stage
  const taskName = rawTaskName && rawTaskName !== '-' ? rawTaskName : '采摘任务'
  const rawResult = progress.text || route.message
  const resultMap = {
    [AUTOMATIC_EVENT_TYPES.taskStarted]: '采摘任务已开始执行',
    [AUTOMATIC_EVENT_TYPES.taskCompleted]: '采摘任务已完成',
    [AUTOMATIC_EVENT_TYPES.taskFailed]: '采摘任务执行异常'
  }
  return {
    level: eventType === AUTOMATIC_EVENT_TYPES.taskFailed ? 'danger' : 'info',
    title: String(taskName),
    content: rawResult && rawResult !== '-' ? String(rawResult) : resultMap[eventType]
  }
}

function normalizeBatteryPercent(value) {
  if (value === null || value === undefined || value === '') return null
  const percent = Number(value)
  if (!Number.isFinite(percent)) return null
  return Math.max(0, Math.min(100, percent))
}

function formatBatteryPercent(value) {
  return Number.isInteger(value) ? String(value) : value.toFixed(1)
}

function buildTimedEventKey(vehicleId, value) {
  const date = new Date(value)
  const time = Number.isNaN(date.getTime()) ? Date.now() : date.getTime()
  return `${vehicleId}:${time}`
}

function calendarDayDifference(from, to) {
  const fromDate = new Date(from)
  const toDate = new Date(to)
  const fromDay = Date.UTC(fromDate.getFullYear(), fromDate.getMonth(), fromDate.getDate())
  const toDay = Date.UTC(toDate.getFullYear(), toDate.getMonth(), toDate.getDate())
  return Math.round((toDay - fromDay) / DAY_MS)
}

function localDateKey(value) {
  const date = new Date(value)
  const pad = (number) => String(number).padStart(2, '0')
  return `${date.getFullYear()}${pad(date.getMonth() + 1)}${pad(date.getDate())}`
}
