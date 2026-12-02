export const MAIN_ARM_NAMES = [
  'neck_arm',
  'large_arm',
  'middle_arm',
  'small_arm',
  'axial_arm',
  'claw_arm',
  'claw_tray'
]

export const ARM_PERIPHERAL_NAMES = [
  'sliding_table',
  'claw_tray_servo',
  'claw_tray_range',
  'claw_inner_range'
]

const COMPATIBLE_MAIN_ARM_GROUPS = [
  MAIN_ARM_NAMES,
  ['large_arm', 'middle_arm', 'small_arm']
]

const OK_TEXT = '\u6b63\u5e38'
const FAULT_TEXT = '\u6545\u969c'
const UNKNOWN_TEXT = '\u672a\u77e5'

export function parseStatusJson(value, options = {}) {
  if (!value) return null
  const normalizeOptions = { connected: true, ...options }
  if (typeof value === 'object') return normalizeStatusPayload(value, normalizeOptions)
  try {
    return normalizeStatusPayload(JSON.parse(value), normalizeOptions)
  } catch {
    return null
  }
}

export function normalizeStatusPayload(status = {}, { vehicleId, connected, updatedAt } = {}) {
  const arm = normalizeArmStatus(status.arm)
  const route = normalizeRouteStatus(status)
  const overall = normalizeOverallStatus(status.overall, arm)

  return {
    ...status,
    vehicleId: vehicleId || status.vehicleId,
    connected: connected !== undefined ? connected : (status.connected ?? false),
    updatedAt: updatedAt !== undefined ? updatedAt : (status.updatedAt || new Date().toISOString()),
    overall,
    arm,
    route
  }
}

export function normalizeArmStatus(rawArm = {}) {
  const hasNewStructure = Boolean(
    rawArm.mainArms ||
    rawArm.main_arms ||
    rawArm.peripherals ||
    rawArm.fault ||
    rawArm.normal !== undefined ||
    rawArm.faulty !== undefined
  )

  const rawMainArms = arrayValue(rawArm.mainArms, rawArm.main_arms)
  const rawPeripherals = arrayValue(rawArm.peripherals)
  const legacyDetails = normalizeArmItems(arrayValue(rawArm.details))
  const mainArms = hasNewStructure ? normalizeArmItems(rawMainArms) : legacyDetails.filter(isMainArmName)
  const peripherals = hasNewStructure ? normalizeArmItems(rawPeripherals) : legacyDetails.filter(isPeripheralName)
  const details = hasNewStructure ? mainArms.concat(peripherals) : legacyDetails
  const serviceAvailable = boolValue(
    rawArm.serviceAvailable,
    rawArm.service_available,
    hasNewStructure || details.length > 0
  )

  const rawFaultNames = arrayValue(rawArm.fault?.names, rawArm.fault_names, rawArm.faultNames)
  const detailFaultNames = details.filter(isFaultItem).map((item) => item.name)
  const legacyFaultNames = splitNames(rawArm.armName || rawArm.arm_name)
  const faultNames = uniqueNames(rawFaultNames.concat(detailFaultNames, legacyFaultNames))
  const detailFaultBits = details.reduce((bits, item) => bits | numberValue(item.faultBits), 0)
  const reportedFaultBits = numberValue(
    rawArm.fault?.faultBits,
    rawArm.fault?.fault_bits,
    rawArm.faultBits,
    rawArm.fault_bits
  )
  const faultBits = reportedFaultBits | detailFaultBits

  const hasFaultStructure = hasNewStructure ||
    legacyDetails.length > 0 ||
    hasValue(rawArm.armName) ||
    hasValue(rawArm.arm_name) ||
    hasValue(rawArm.faultBits) ||
    hasValue(rawArm.fault_bits) ||
    hasValue(rawArm.faulty) ||
    hasValue(rawArm.isArmFaulty) ||
    hasValue(rawArm.is_arm_faulty) ||
    hasValue(rawArm.normal) ||
    hasValue(rawArm.isArmNormal) ||
    hasValue(rawArm.is_arm_normal)
  const hasFault = faultNames.length > 0 || faultBits !== 0
  const rawLevel = normalizeLevel(rawArm.level)
  const hasExplicitLevel = hasValue(rawArm.level)
  const faulty = hasFaultStructure
    ? serviceAvailable && (hasFault || boolValue(rawArm.faulty, rawArm.isArmFaulty, rawArm.is_arm_faulty) || rawLevel === 'ERROR')
    : serviceAvailable && boolValue(rawArm.faulty, rawArm.isArmFaulty, rawArm.is_arm_faulty)
  const mainArmsComplete = COMPATIBLE_MAIN_ARM_GROUPS.some((names) =>
    names.every((name) => mainArms.some((item) => item.name === name))
  )
  const mainArmsNormal = serviceAvailable &&
    mainArmsComplete &&
    mainArms.every((item) => item.level === 'OK' && numberValue(item.faultBits) === 0)
  const normal = hasNewStructure
    ? mainArmsNormal
    : boolValue(rawArm.isArmNormal, rawArm.is_arm_normal, rawArm.normal, serviceAvailable && !faulty)
  const level = normalizeArmLevel(rawArm.level, {
    serviceAvailable,
    faulty,
    normal,
    items: details,
    hasExplicitLevel
  })

  return {
    ...rawArm,
    serviceAvailable,
    level,
    normal,
    faulty,
    mainArmCount: MAIN_ARM_NAMES.length,
    fault: {
      ...(rawArm.fault || {}),
      names: faultNames,
      faultBits
    },
    mainArms,
    peripherals,
    isArmNormal: normal,
    isArmFaulty: faulty,
    armName: faultNames.length > 0 ? faultNames.join(',') : OK_TEXT,
    faultBits,
    details
  }
}

export function normalizeRouteStatus(status = {}) {
  const source = status.route ||
    status.routeStatus ||
    status.route_status ||
    status.navigation ||
    status.navigationStatus ||
    status.navigation_status ||
    status.nav ||
    status.navStatus ||
    status.nav_status ||
    status
  const hasRouteFields = source.actionServerAvailable !== undefined ||
    source.action_server_available !== undefined ||
    source.state !== undefined ||
    source.status !== undefined ||
    source.actionState !== undefined ||
    source.action_state !== undefined ||
    source.stage !== undefined ||
    source.lastNodeId !== undefined ||
    source.last_node_id !== undefined

  if (!hasRouteFields && !status.route) return status.route

  const actionServerAvailable = boolValue(
    source.actionServerAvailable,
    source.action_server_available,
    source.available,
    source.serviceAvailable,
    source.service_available,
    source.enabled
  )

  return {
    ...(status.route || {}),
    enabled: boolValue(source.enabled, source.enable, actionServerAvailable),
    actionServerAvailable,
    state: source.state || source.status || source.actionState || source.action_state || (actionServerAvailable ? 'IDLE' : 'UNKNOWN'),
    stage: source.stage || '-',
    message: source.message || source.legacyStatus || source.legacy_status || '-',
    lastNodeId: numberValue(source.lastNodeId, source.last_node_id, 0),
    nextNodeId: numberValue(source.nextNodeId, source.next_node_id, 0),
    currentEdgeId: numberValue(source.currentEdgeId, source.current_edge_id, 0),
    rerouted: boolValue(source.rerouted, source.reroute, false)
  }
}

function normalizeOverallStatus(rawOverall = {}, arm) {
  const sourceLevel = normalizeLevel(rawOverall.level || rawOverall.status || rawOverall.state)
  let level = sourceLevel
  if (level === 'UNKNOWN' && rawOverall.level === undefined) {
    level = arm.level === 'OK' ? 'OK' : 'UNKNOWN'
  }
  if (arm.level === 'ERROR') level = 'ERROR'
  if (arm.level === 'UNKNOWN') level = 'UNKNOWN'

  return {
    ...rawOverall,
    level,
    text: rawOverall.text && sourceLevel === level ? rawOverall.text : overallText(level)
  }
}

function normalizeArmItems(items) {
  return items
    .filter((item) => item && typeof item === 'object')
    .map((item) => {
      const faultBits = numberValue(item.faultBits, item.fault_bits, 0)
      const level = normalizeLevel(item.level || item.levelText || item.level_text || item.stateText || item.state_text)
      const hasExplicitLevel = hasValue(item.level) || hasValue(item.levelText) || hasValue(item.level_text) || hasValue(item.stateText) || hasValue(item.state_text)
      const normalizedLevel = faultBits !== 0
        ? 'ERROR'
        : hasExplicitLevel && level === 'UNKNOWN'
          ? 'UNKNOWN'
          : level !== 'UNKNOWN'
            ? level
            : 'OK'

      return {
        ...item,
        name: item.name || item.armName || item.arm_name || UNKNOWN_TEXT,
        level: normalizedLevel,
        faultBits,
        message: item.message || (faultBits === 0 ? OK_TEXT : FAULT_TEXT),
        timeSinceLastMsgSec: numberValue(item.timeSinceLastMsgSec, item.time_since_last_msg_sec, 0),
        lossRate: numberValue(item.lossRate, item.loss_rate, 0),
        maxDisconnectSec: numberValue(item.maxDisconnectSec, item.max_disconnect_sec, 0),
        totalMsgs: numberValue(item.totalMsgs, item.total_msgs, 0),
        lostEvents: numberValue(item.lostEvents, item.lost_events, 0)
      }
    })
}

function normalizeArmLevel(level, { serviceAvailable, faulty, normal, items, hasExplicitLevel }) {
  const normalized = normalizeLevel(level)
  if (hasExplicitLevel) {
    if (normalized === 'ERROR') return 'ERROR'
    if (!serviceAvailable) return 'UNKNOWN'
    if (normalized === 'OK' && (faulty || items.some(isFaultItem))) return 'ERROR'
    if (normalized !== 'UNKNOWN') return normalized
    return 'UNKNOWN'
  }
  if (!serviceAvailable) return 'UNKNOWN'
  if (faulty || items.some(isFaultItem)) return 'ERROR'
  if (normalized !== 'UNKNOWN') return normalized
  if (items.some((item) => item.level === 'WARN')) return 'WARN'
  if (normal) return 'OK'
  return 'UNKNOWN'
}

function normalizeLevel(value) {
  const text = String(value || '').trim().toUpperCase()
  if (['OK', 'NORMAL', 'HEALTHY', '\u6b63\u5e38'].includes(text)) return 'OK'
  if (['ERROR', 'FAULT', 'FAULTY', '\u6545\u969c'].includes(text)) return 'ERROR'
  if (['WARN', 'WARNING', '\u544a\u8b66'].includes(text)) return 'WARN'
  return 'UNKNOWN'
}

function overallText(level) {
  if (level === 'OK') return '\u7cfb\u7edf\u6b63\u5e38'
  if (level === 'WARN') return '\u5b58\u5728\u544a\u8b66'
  if (level === 'ERROR') return '\u5b58\u5728\u6545\u969c'
  return '\u7b49\u5f85\u6570\u636e'
}

function isFaultItem(item) {
  return item.level === 'ERROR' || numberValue(item.faultBits) !== 0
}

function isMainArmName(item) {
  return COMPATIBLE_MAIN_ARM_GROUPS.some((names) => names.includes(item?.name))
}

function isPeripheralName(item) {
  return ARM_PERIPHERAL_NAMES.includes(item?.name)
}

function arrayValue(...values) {
  const value = values.find((item) => Array.isArray(item))
  return value || []
}

function splitNames(value) {
  if (!value || value === OK_TEXT || value === '-' || value === UNKNOWN_TEXT) return []
  return String(value)
    .split(',')
    .map((item) => item.trim())
    .filter(Boolean)
}

function uniqueNames(names) {
  return [...new Set(names.filter(Boolean))]
}

function boolValue(...values) {
  const value = values.find((item) => item !== undefined && item !== null)
  if (typeof value === 'boolean') return value
  if (typeof value === 'number') return value !== 0
  if (typeof value === 'string') return ['true', '1', 'yes', 'available'].includes(value.toLowerCase())
  return false
}

function hasValue(value) {
  return value !== undefined && value !== null && String(value).trim() !== ''
}

function numberValue(...values) {
  const value = values.find((item) => item !== undefined && item !== null)
  const number = Number(value)
  return Number.isNaN(number) ? 0 : number
}
