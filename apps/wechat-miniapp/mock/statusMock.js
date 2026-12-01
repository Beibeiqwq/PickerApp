const deviceNames = ['scan', 'imu', 'encoder', 'battery', 'steering']
const armNames = [
  'large_arm',
  'middle_arm',
  'small_arm',
  'sliding_table',
  'claw_tray_servo',
  'claw_tray_range',
  'claw_inner_range'
]

let tick = 0

function pad(value) {
  return String(value).padStart(2, '0')
}

function nowText() {
  const date = new Date()
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`
}

function makeDevice(name, index) {
  const isWarn = tick % 18 === 8 && index === 1
  const isError = tick % 30 === 15 && index === 3
  const level = isError ? 'ERROR' : isWarn ? 'WARN' : 'OK'

  return {
    name,
    level,
    timeSinceLastMsgSec: Number((0.1 + index * 0.07).toFixed(2)),
    lossRate: isWarn ? 0.03 : 0,
    maxDisconnectSec: isError ? 6.2 : 0,
    totalMsgs: 1200 + tick * 5 + index * 37,
    lostEvents: isWarn || isError ? 1 : 0
  }
}

function makeArmDetail(name, index) {
  const isFault = tick % 26 === 13 && index === 3
  return {
    name,
    level: isFault ? 'ERROR' : 'OK',
    faultBits: isFault ? 0x80 : 0,
    message: isFault ? '软件/通信故障' : '正常',
    timeSinceLastMsgSec: Number((0.3 + index * 0.15).toFixed(2))
  }
}

export function createMockStatus() {
  tick += 1

  const devices = deviceNames.map(makeDevice)
  const armDetails = armNames.map(makeArmDetail)
  const problemDevices = devices.filter((item) => item.level !== 'OK')
  const problemArms = armDetails.filter((item) => item.level !== 'OK')
  const hasError = [...problemDevices, ...problemArms].some((item) => item.level === 'ERROR')
  const hasWarn = [...problemDevices, ...problemArms].some((item) => item.level === 'WARN')
  const overallLevel = hasError ? 'ERROR' : hasWarn ? 'WARN' : 'OK'

  return {
    connected: true,
    updatedAt: nowText(),
    overall: {
      level: overallLevel,
      text: overallLevel === 'OK' ? '系统正常' : overallLevel === 'WARN' ? '存在告警' : '存在故障'
    },
    battery: {
      percent: Math.max(12, Number((86.5 - tick * 0.04).toFixed(1))),
      level: devices.find((item) => item.name === 'battery')?.level || 'UNKNOWN'
    },
    devices,
    arm: {
      serviceAvailable: true,
      level: problemArms.length > 0 ? 'ERROR' : 'OK',
      isArmNormal: problemArms.length === 0,
      isArmFaulty: problemArms.length > 0,
      armName: problemArms.length > 0 ? problemArms.map((item) => item.name).join(',') : '正常',
      faultBits: problemArms.length > 0 ? 0x80 : 0,
      details: armDetails
    },
    route: {
      enabled: true,
      actionServerAvailable: true,
      state: tick % 20 < 10 ? 'IDLE' : 'EXECUTING',
      stage: tick % 20 < 10 ? '-' : 'follow_path',
      message: tick % 20 < 10 ? '等待任务' : '路径跟随中',
      lastNodeId: 12,
      nextNodeId: 13,
      currentEdgeId: 27,
      rerouted: tick % 40 > 34
    }
  }
}
