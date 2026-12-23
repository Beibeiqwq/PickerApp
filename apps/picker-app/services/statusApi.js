import { STATUS_WS_BASE_URL } from '../config/api'
import { getToken } from '../stores/session'
import { fetchVehicleStatus } from './vehicleApi'

export const ROUTE_ZONE_COLORS = Object.freeze({
  charging: '#F59E0B',
  receiving: '#2F93EB',
  unloading: '#D15A5A',
  picking: '#38AD6B',
  public: '#8B7AC0'
})

export function normalizeStatus(raw) {
  const base = createEmptyStatus()
  if (!raw) return base
  const arm = normalizeArm(raw.arm, base.arm)
  const route = normalizeRoute(getRouteSource(raw), base.route)

  return {
    ...base,
    ...raw,
    updatedAt: formatLocalTime(raw.updatedAt || raw.updated_at || base.updatedAt),
    overall: {
      ...base.overall,
      ...(raw.overall || {})
    },
    battery: {
      ...base.battery,
      ...(raw.battery || {})
    },
    arm,
    route,
    route_visualization: normalizeRouteVisualization(raw.route_visualization)
  }
}

function normalizeRouteVisualization(value) {
  if (!value || typeof value !== 'object') return createEmptyRouteVisualization()
  const valid = value.pose_valid === true
  return {
    ...createEmptyRouteVisualization(),
    ...value,
    schema_version: Number(value.schema_version) || 1,
    map_id: typeof value.map_id === 'string' ? value.map_id : '',
    map_version: value.map_version ?? null,
    pose_valid: valid,
    x: valid && Number.isFinite(Number(value.x)) ? Number(value.x) : null,
    y: valid && Number.isFinite(Number(value.y)) ? Number(value.y) : null,
    yaw: valid && Number.isFinite(Number(value.yaw)) ? Number(value.yaw) : null,
    zone_ids: valid && Array.isArray(value.zone_ids) ? value.zone_ids.map(String) : [],
    nearest_edge: valid && value.nearest_edge ? value.nearest_edge : null
  }
}

function getRouteSource(raw) {
  return raw.route ||
    raw.routeStatus ||
    raw.route_status ||
    raw.navigation ||
    raw.navigationStatus ||
    raw.navigation_status ||
    raw.nav ||
    raw.navStatus ||
    raw.nav_status ||
    raw
}

function normalizeArm(rawArm = {}, baseArm) {
  const faultBits = numberValue(rawArm.faultBits, rawArm.fault_bits, baseArm.faultBits)
  const isArmFaulty = booleanValue(rawArm.isArmFaulty, rawArm.is_arm_faulty, faultBits !== 0)
  const isArmNormal = booleanValue(rawArm.isArmNormal, rawArm.is_arm_normal, !isArmFaulty && faultBits === 0)
  const level = normalizeArmLevel(rawArm.level, rawArm.stateText, rawArm.state_text, rawArm.severity, isArmFaulty, isArmNormal)

  return {
    ...baseArm,
    ...rawArm,
    serviceAvailable: booleanValue(rawArm.serviceAvailable, rawArm.service_available, baseArm.serviceAvailable),
    level,
    isArmNormal,
    isArmFaulty,
    armName: rawArm.armName || rawArm.arm_name || baseArm.armName,
    faultBits,
    details: normalizeArmDetails(rawArm.details || baseArm.details)
  }
}

function normalizeArmDetails(details = []) {
  return details.map((item) => {
    const faultBits = numberValue(item.faultBits, item.fault_bits, 0)
    const level = normalizeArmLevel(item.level, item.levelText, item.level_text, item.severity, faultBits !== 0, faultBits === 0)
    return {
      ...item,
      level,
      faultBits,
      message: item.message || (faultBits === 0 ? '正常' : '故障')
    }
  })
}

function normalizeArmLevel(level, stateText, stateTextSnake, severity, isFaulty, isNormal) {
  const text = String(level || stateText || stateTextSnake || '').toUpperCase()
  if (['OK', 'NORMAL', 'HEALTHY', '正常'].includes(text)) return 'OK'
  if (['ERROR', 'FAULT', 'FAULTY', '故障'].includes(text)) return 'ERROR'
  if (['WARN', 'WARNING', '告警'].includes(text)) return 'WARN'
  if (Number(severity) >= 3) return 'ERROR'
  if (Number(severity) === 2) return 'WARN'
  if (Number(severity) === 1) return 'OK'
  if (isFaulty) return 'ERROR'
  if (isNormal) return 'OK'
  return 'UNKNOWN'
}

function normalizeRoute(rawRoute = {}, baseRoute) {
  const actionServerAvailable = booleanValue(
    rawRoute.actionServerAvailable,
    rawRoute.action_server_available,
    rawRoute.available,
    rawRoute.serviceAvailable,
    rawRoute.service_available,
    baseRoute.actionServerAvailable
  )
  const enabled = booleanValue(rawRoute.enabled, rawRoute.enable, actionServerAvailable, baseRoute.enabled)

  return {
    ...baseRoute,
    ...rawRoute,
    enabled,
    actionServerAvailable,
    state: normalizeRouteState(rawRoute.state || rawRoute.status || rawRoute.actionState || rawRoute.action_state, actionServerAvailable),
    stage: rawRoute.stage || baseRoute.stage,
    message: rawRoute.message || rawRoute.legacyStatus || rawRoute.legacy_status || baseRoute.message,
    lastNodeId: numberValue(rawRoute.lastNodeId, rawRoute.last_node_id, baseRoute.lastNodeId),
    nextNodeId: numberValue(rawRoute.nextNodeId, rawRoute.next_node_id, baseRoute.nextNodeId),
    currentEdgeId: numberValue(rawRoute.currentEdgeId, rawRoute.current_edge_id, baseRoute.currentEdgeId),
    rerouted: booleanValue(rawRoute.rerouted, rawRoute.reroute, baseRoute.rerouted)
  }
}

function normalizeRouteState(value, actionServerAvailable) {
  const text = String(value || '').toUpperCase()
  if (!text || text === 'UNKNOWN') return actionServerAvailable ? '空闲' : 'UNKNOWN'
  if (text === 'DEPOSIT_BLOCKED') return '押金未缴'
  if (text === 'SUCCEEDED') return '完成'
  if (text === 'EXECUTING') return '执行中'
  if (text === 'CANCELING') return '取消中'
  if (text === 'CANCELED') return '已取消'
  if (text === 'ABORTED') return '失败'
  if (text === 'ACCEPTED') return '已接收'
  if (text === 'IDLE') return '空闲'
  return value
}

function booleanValue(...values) {
  const value = values.find((item) => item !== undefined && item !== null)
  if (typeof value === 'boolean') return value
  if (typeof value === 'number') return value !== 0
  if (typeof value === 'string') return ['true', '1', 'yes', 'available'].includes(value.toLowerCase())
  return false
}

function numberValue(...values) {
  const value = values.find((item) => item !== undefined && item !== null)
  const number = Number(value)
  return Number.isNaN(number) ? 0 : number
}

function formatLocalTime(value) {
  if (!value || value === '-') return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`
}

export function createEmptyStatus() {
  return {
    connected: false,
    updatedAt: '-',
    overall: { level: 'UNKNOWN', text: '等待数据' },
    battery: { percent: 0, level: 'UNKNOWN' },
    devices: [],
    arm: {
      serviceAvailable: false,
      level: 'UNKNOWN',
      isArmNormal: false,
      isArmFaulty: false,
      armName: '-',
      faultBits: 0,
      details: []
    },
    route: {
      enabled: false,
      actionServerAvailable: false,
      state: 'UNKNOWN',
      stage: '-',
      message: '-',
      lastNodeId: 0,
      nextNodeId: 0,
      currentEdgeId: 0,
      rerouted: false
    },
    route_visualization: createEmptyRouteVisualization(),
    billingStatus: 'normal',
    billingBlocked: false,
    billingReason: '',
    billingMessage: '',
    overdueCents: 0,
    overdueCount: 0,
    overdueItems: [],
    depositAmountCents: 0,
    depositPaidCents: 0,
    depositPendingCents: 0,
    depositStatus: 'waived',
    depositBlocked: false,
    depositReason: '',
    depositMessage: '',
    depositRemark: ''
  }
}

function createEmptyRouteVisualization() {
  return {
    schema_version: 1,
    map_id: '',
    map_version: null,
    pose_valid: false,
    frame_id: 'map',
    x: null,
    y: null,
    yaw: null,
    updated_at: '',
    zone_ids: [],
    nearest_edge: null
  }
}

export async function getStatusSnapshot(vehicleId) {
  return normalizeStatus(await fetchVehicleStatus(vehicleId))
}

export function connectStatusStream(vehicleId, { onMessage, onOpen, onClose, onError, onRevoked } = {}) {
  const RECONNECT_DELAY_MS = 3000
  let socketTask = null
  let reconnectTimer = null
  let stopped = false
  let openedOnce = false
  let messageVersion = 0

  const clearReconnectTimer = () => {
    if (!reconnectTimer) return
    clearTimeout(reconnectTimer)
    reconnectTimer = null
  }

  const scheduleReconnect = () => {
    if (stopped || reconnectTimer) return
    reconnectTimer = setTimeout(() => {
      reconnectTimer = null
      connect()
    }, RECONNECT_DELAY_MS)
  }

  const refreshSnapshot = async (task, version) => {
    try {
      const snapshot = await getStatusSnapshot(vehicleId)
      if (!stopped && socketTask === task && version === messageVersion) onMessage?.(snapshot)
    } catch (error) {
      if (!stopped && socketTask === task && version === messageVersion) onError?.(error)
    }
  }

  const closeSocketTask = (task) => {
    if (!task || typeof task.close !== 'function') return
    task.close({ complete: () => {} })
  }

  const handleAccessRevoked = (data = {}, task = socketTask, shouldClose = true) => {
    if (stopped) return
    const message = data.message && data.message !== 'access revoked'
      ? data.message
      : '权限已变更，实时状态连接已断开'
    stopped = true
    clearReconnectTimer()
    if (socketTask === task) socketTask = null
    if (shouldClose) closeSocketTask(task)
    onRevoked && onRevoked({
      ...data,
      message
    })
  }

  const connect = () => {
    if (stopped || socketTask) return

    const token = encodeURIComponent(getToken())
    const currentTask = uni.connectSocket({
      url: `${STATUS_WS_BASE_URL}/ws/vehicles/${vehicleId}/status?token=${token}`,
      complete: () => {}
    })
    socketTask = currentTask

    currentTask.onOpen(() => {
      if (stopped || socketTask !== currentTask) return
      clearReconnectTimer()
      const shouldRefreshSnapshot = openedOnce
      openedOnce = true
      onOpen && onOpen()
      if (shouldRefreshSnapshot) refreshSnapshot(currentTask, messageVersion)
    })

    currentTask.onMessage((event) => {
      if (stopped || socketTask !== currentTask) return
      try {
        const data = typeof event.data === 'string' ? JSON.parse(event.data) : event.data
        if (data?.type === 'access_revoked') {
          handleAccessRevoked(data, currentTask)
          return
        }
        messageVersion += 1
        onMessage?.(normalizeStatus(data))
      } catch (error) {
        onError && onError(error)
      }
    })

    currentTask.onClose((event) => {
      if (stopped || socketTask !== currentTask) return
      socketTask = null
      if (Number(event?.code) === 4003) {
        handleAccessRevoked({ message: event?.reason }, currentTask, false)
        return
      }
      onClose && onClose()
      scheduleReconnect()
    })

    currentTask.onError((error) => {
      if (stopped || socketTask !== currentTask) return
      socketTask = null
      onError && onError(error)
      closeSocketTask(currentTask)
      scheduleReconnect()
    })
  }

  connect()

  return {
    close() {
      stopped = true
      clearReconnectTimer()
      closeSocketTask(socketTask)
      socketTask = null
    }
  }
}
