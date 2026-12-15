export const LEVEL_META = {
  OK: { text: '正常', className: 'level-ok', order: 1 },
  WARN: { text: '告警', className: 'level-warn', order: 2 },
  ERROR: { text: '故障', className: 'level-error', order: 3 },
  UNKNOWN: { text: '未知', className: 'level-unknown', order: 0 }
}

export const STATUS_NAME_TEXT = {
  scan: '激光雷达',
  imu: '陀螺仪',
  encoder: '轮速编码器',
  wheel: '轮速',
  wheel_encoder: '轮速编码器',
  battery: '电池',
  steering: '转向',
  neck_arm: '颈部机械臂',
  large_arm: '大臂',
  middle_arm: '中臂',
  small_arm: '小臂',
  axial_arm: '轴向臂',
  claw_arm: '夹爪臂',
  claw_tray: '爪盘',
  sliding_table: '小臂滑台',
  claw_tray_servo: '爪盘舵机',
  claw_tray_range: '爪盘测距',
  claw_inner_range: '爪内测距',
  claw_metal_detection: '金属检测',
  unknown_fault_arm: '未知故障机械臂'
}

const STATUS_MESSAGE_TEXT = {
  ok: '正常',
  normal: '正常',
  healthy: '正常',
  warn: '告警',
  warning: '告警',
  error: '故障',
  fault: '故障',
  faulty: '故障',
  unknown: '状态未知',
  timeout: '状态超时',
  'software fault': '软件故障',
  'communication fault': '通信故障',
  'software/communication fault': '软件/通信故障',
  'no status message': '未收到状态消息'
}

export function getLevelMeta(level) {
  return LEVEL_META[level] || LEVEL_META.UNKNOWN
}

export function getVehicleLevelText(level) {
  const { text, order } = getLevelMeta(String(level || '').toUpperCase())
  return order ? text : '等待数据'
}

export function formatStatusName(value) {
  const name = String(value || '').trim()
  if (!name) return '-'
  return STATUS_NAME_TEXT[name] || name
}

export function formatStatusNames(value) {
  const names = Array.isArray(value)
    ? value
    : String(value || '').split(/[,，]/)

  const text = names
    .map((item) => formatStatusName(item))
    .filter((item) => item && item !== '-')
    .join('、')

  return text || '-'
}

export function formatStatusMessage(value) {
  const text = String(value || '').trim()
  if (!text) return '-'
  return STATUS_MESSAGE_TEXT[text.toLowerCase()] || text
}

const FAULT_STATUS_TEXT = {
  '故障码非零': '部件报错',
  '等待串口接收数据': '等待串口数据'
}

function readFaultPart(part) {
  const match = part.match(/^([a-z_]\w*)\s*[:：]\s*(.+)$/i)
  if (!match) return null

  const [, code, message] = match
  const key = code.toLowerCase()
  const name = formatStatusName(key)
  if (name === key) return null

  const labels = [code, name]
  if (key === 'claw_tray_range') labels.push('爪托测距')
  const repeatedName = labels.find((label) => message.startsWith(`${label} `))
  const detail = repeatedName ? message.slice(repeatedName.length).trim() : message
  return { name, status: FAULT_STATUS_TEXT[detail] || formatStatusMessage(detail) }
}

export function groupFaultDescription(value) {
  const text = String(value || '').trim()
  const byStatus = new Map()
  const notes = []
  for (const part of text.split(/[；;]/).map((item) => item.trim()).filter(Boolean)) {
    const entry = readFaultPart(part)
    if (!entry) {
      notes.push(part)
      continue
    }
    if (!byStatus.has(entry.status)) byStatus.set(entry.status, new Set())
    byStatus.get(entry.status).add(entry.name)
  }
  const groups = Array.from(byStatus, ([status, names]) => ({ status, names: [...names] }))
  return { groups, note: groups.length ? notes.join('；') : text }
}

export function formatFaultPreview(value) {
  const { groups, note } = groupFaultDescription(value)
  const names = [...new Set(groups.flatMap((group) => group.names))]
  if (names.length <= 2) return names.join('、') || note
  return `${names.slice(0, 2).join('、')}等 ${names.length} 个部件`
}

export function formatPercent(value) {
  if (typeof value !== 'number' || Number.isNaN(value)) return '-'
  return `${value.toFixed(1)}%`
}

export function formatSeconds(value) {
  if (typeof value !== 'number' || Number.isNaN(value)) return '-'
  return `${value.toFixed(2)}s`
}

export function formatLossRate(value) {
  if (typeof value !== 'number' || Number.isNaN(value)) return '-'
  return `${(value * 100).toFixed(1)}%`
}

export function formatFaultBits(value) {
  const bits = Number(value || 0) & 0xff
  return `0x${bits.toString(16).padStart(2, '0').toUpperCase()}`
}

export function buildProblemSummary(status) {
  if (!status) return ['等待状态数据']

  const problems = []
  ;(status.devices || []).forEach((item) => {
    if (item.level && item.level !== 'OK') {
      problems.push(`${formatStatusName(item.name)}: ${getLevelMeta(item.level).text}`)
    }
  })

  ;((status.arm && status.arm.details) || []).forEach((item) => {
    if (item.level && item.level !== 'OK') {
      const message = item.message ? formatStatusMessage(item.message) : getLevelMeta(item.level).text
      problems.push(`${formatStatusName(item.name)}: ${message}`)
    }
  })

  return problems.length > 0 ? problems : ['当前无异常']
}
