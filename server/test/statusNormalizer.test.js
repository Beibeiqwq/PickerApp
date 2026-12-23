import test from 'node:test'
import assert from 'node:assert/strict'
import { normalizeArmStatus, normalizeStatusPayload } from '../src/utils/statusNormalizer.js'

const MAIN_ARM_NAMES = [
  'neck_arm',
  'large_arm',
  'middle_arm',
  'small_arm',
  'axial_arm',
  'claw_arm',
  'claw_tray'
]

const PERIPHERAL_NAMES = [
  'sliding_table',
  'claw_tray_range',
  'claw_inner_range'
]

test('服务可用、7 个主臂正常', () => {
  const status = normalizeStatusPayload({
    overall: { level: 'OK', text: '系统正常' },
    arm: {
      serviceAvailable: true,
      level: 'OK',
      normal: true,
      faulty: false,
      mainArmCount: 7,
      fault: { names: [], faultBits: 0 },
      mainArms: MAIN_ARM_NAMES.map((name) => ({ name, level: 'OK', faultBits: 0, message: '正常' })),
      peripherals: PERIPHERAL_NAMES.map((name) => ({ name, level: 'OK', faultBits: 0, message: '正常' }))
    }
  })

  assert.equal(status.arm.serviceAvailable, true)
  assert.equal(status.arm.normal, true)
  assert.equal(status.arm.faulty, false)
  assert.equal(status.arm.level, 'OK')
  assert.equal(status.overall.level, 'OK')
  assert.equal(status.arm.mainArms.length, 7)
  assert.equal(status.arm.peripherals.length, 3)
})

test('状态转发保留 route_visualization 子对象', () => {
  const routeVisualization = {
    schema_version: 1,
    map_id: 'demo_map_v1',
    pose_valid: true,
    frame_id: 'map',
    x: 1.2,
    y: 3.4,
    yaw: 0.5,
    updated_at: '2026-12-23T08:00:00Z',
    zone_ids: ['charging_1'],
    nearest_edge: { edge_id: 12, name: '入口', distance_m: 0.18, projection_x: 1.1, projection_y: 3.3 }
  }
  const normalized = normalizeStatusPayload({ route_visualization: routeVisualization }, { vehicleId: 'vehicle-1', connected: true })
  assert.deepEqual(normalized.route_visualization, routeVisualization)
})

test('某一个主臂故障', () => {
  const status = normalizeStatusPayload({
    overall: { level: 'OK', text: '系统正常' },
    arm: {
      serviceAvailable: true,
      level: 'ERROR',
      normal: false,
      faulty: true,
      fault: { names: ['middle_arm'], faultBits: 0x80 },
      mainArms: MAIN_ARM_NAMES.map((name) => (
        name === 'middle_arm'
          ? { name, level: 'ERROR', faultBits: 0x80, message: '故障' }
          : { name, level: 'OK', faultBits: 0, message: '正常' }
      )),
      peripherals: PERIPHERAL_NAMES.map((name) => ({ name, level: 'OK', faultBits: 0, message: '正常' }))
    }
  })

  assert.equal(status.arm.normal, false)
  assert.equal(status.arm.faulty, true)
  assert.equal(status.arm.level, 'ERROR')
  assert.equal(status.overall.level, 'ERROR')
  assert.ok(status.arm.fault.names.includes('middle_arm'))
})

test('某一个外设故障', () => {
  const status = normalizeStatusPayload({
    overall: { level: 'OK', text: '系统正常' },
    arm: {
      serviceAvailable: true,
      level: 'WARN',
      normal: true,
      faulty: true,
      fault: { names: ['sliding_table'], faultBits: 0x08 },
      mainArms: MAIN_ARM_NAMES.map((name) => ({ name, level: 'OK', faultBits: 0, message: '正常' })),
      peripherals: [
        { name: 'sliding_table', level: 'ERROR', faultBits: 0x08, message: '故障' },
        { name: 'claw_tray_range', level: 'OK', faultBits: 0, message: '正常' },
        { name: 'claw_inner_range', level: 'OK', faultBits: 0, message: '正常' }
      ]
    }
  })

  assert.equal(status.arm.normal, true)
  assert.equal(status.arm.faulty, true)
  assert.equal(status.arm.level, 'WARN')
  assert.equal(status.overall.level, 'OK')
  assert.ok(status.arm.fault.names.includes('sliding_table'))
})

test('serviceAvailable=false 且明确 ERROR 时整体异常', () => {
  const status = normalizeStatusPayload({
    overall: { level: 'OK', text: '系统正常' },
    arm: {
      serviceAvailable: false,
      level: 'ERROR',
      normal: false,
      faulty: true,
      fault: { names: ['middle_arm'], faultBits: 0x80 },
      mainArms: [],
      peripherals: []
    }
  })

  assert.equal(status.arm.serviceAvailable, false)
  assert.equal(status.arm.level, 'ERROR')
  assert.equal(status.overall.level, 'ERROR')
})

test('serviceAvailable=false 且明确 UNKNOWN 时整体未知', () => {
  const status = normalizeStatusPayload({
    overall: { level: 'OK', text: '系统正常' },
    arm: {
      serviceAvailable: false,
      level: 'UNKNOWN',
      normal: false,
      faulty: false,
      fault: { names: [], faultBits: 0 },
      mainArms: [],
      peripherals: []
    }
  })

  assert.equal(status.arm.serviceAvailable, false)
  assert.equal(status.arm.level, 'UNKNOWN')
  assert.equal(status.overall.level, 'UNKNOWN')
})

test('arm.level 为 UNKNOWN 时整体视为未知', () => {
  const status = normalizeStatusPayload({
    overall: { level: 'ERROR', text: '存在故障' },
    arm: {
      serviceAvailable: true,
      level: 'UNKNOWN',
      normal: false,
      faulty: false,
      fault: { names: [], faultBits: 0 },
      mainArms: [],
      peripherals: []
    }
  })

  assert.equal(status.arm.level, 'UNKNOWN')
  assert.equal(status.overall.level, 'UNKNOWN')
})

test('旧结构回退解析', () => {
  const status = normalizeStatusPayload({
    overall: { level: 'OK', text: '系统正常' },
    arm: {
      serviceAvailable: true,
      isArmNormal: false,
      isArmFaulty: true,
      armName: 'middle_arm,sliding_table',
      faultBits: 0x80,
      details: [
        { name: 'middle_arm', level: 'ERROR', faultBits: 0x80, message: '故障' },
        { name: 'sliding_table', level: 'ERROR', faultBits: 0x08, message: '故障' }
      ]
    }
  })

  assert.equal(status.arm.faulty, true)
  assert.equal(status.arm.normal, false)
  assert.ok(status.arm.fault.names.includes('middle_arm'))
  assert.ok(status.arm.fault.names.includes('sliding_table'))
})

test('normalizeArmStatus keeps new structure fields', () => {
  const arm = normalizeArmStatus({
    serviceAvailable: true,
    level: 'OK',
    normal: true,
    faulty: false,
    fault: { names: [], faultBits: 0 },
    mainArms: MAIN_ARM_NAMES.map((name) => ({ name, level: 'OK', faultBits: 0, message: '正常' })),
    peripherals: PERIPHERAL_NAMES.map((name) => ({ name, level: 'OK', faultBits: 0, message: '正常' }))
  })

  assert.equal(arm.mainArmCount, 7)
  assert.equal(arm.mainArms.length, 7)
  assert.equal(arm.peripherals.length, 3)
  assert.equal(arm.faultBits, 0)
})

test('兼容 ROS 当前三段主臂和夹爪外设命名', () => {
  const status = normalizeStatusPayload({
    arm: {
      serviceAvailable: true,
      mainArms: ['large_arm', 'middle_arm', 'small_arm'].map((name) => ({
        name,
        faultBits: 0
      })),
      peripherals: ['sliding_table', 'claw_tray_servo', 'claw_tray_range', 'claw_inner_range'].map((name) => ({
        name,
        faultBits: 0
      }))
    }
  })

  assert.equal(status.arm.normal, true)
  assert.equal(status.arm.faulty, false)
  assert.equal(status.arm.level, 'OK')
  assert.equal(status.overall.level, 'OK')
  assert.equal(status.arm.peripherals.length, 4)
})
