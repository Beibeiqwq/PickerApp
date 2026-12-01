import test, { after } from 'node:test'
import assert from 'node:assert/strict'
import {
  AUTOMATIC_EVENT_TYPES,
  initialBatteryState,
  normalizeTaskState,
  resolveBatteryTransition,
  resolveTaskTransition
} from '../src/services/automaticMessageService.js'
import { pool } from '../src/db.js'

after(async () => {
  await pool.end()
})

test('first battery report establishes a state without emitting an event', () => {
  assert.equal(initialBatteryState(100), 'full')
  assert.equal(initialBatteryState(20), 'low')
  assert.equal(initialBatteryState(10), 'critical')

  const delayedBatteryBaseline = resolveBatteryTransition('unknown', null, 8)
  assert.equal(delayedBatteryBaseline.state, 'critical')
  assert.deepEqual(delayedBatteryBaseline.eventTypes, [])
})

test('battery thresholds emit low and critical events once', () => {
  const low = resolveBatteryTransition('normal', 21, 20)
  assert.equal(low.state, 'low')
  assert.deepEqual(low.eventTypes, [AUTOMATIC_EVENT_TYPES.batteryLow])

  const critical = resolveBatteryTransition('low', 11, 10)
  assert.equal(critical.state, 'critical')
  assert.deepEqual(critical.eventTypes, [AUTOMATIC_EVENT_TYPES.batteryCritical])
})

test('battery hysteresis prevents repeated threshold messages', () => {
  const lowWave = resolveBatteryTransition('low', 19, 21)
  assert.equal(lowWave.state, 'low')
  assert.deepEqual(lowWave.eventTypes, [])

  const criticalWave = resolveBatteryTransition('critical', 10, 14)
  assert.equal(criticalWave.state, 'critical')
  assert.deepEqual(criticalWave.eventTypes, [])
})

test('battery reminders rearm only after their recovery thresholds', () => {
  assert.equal(resolveBatteryTransition('low', 24, 26).state, 'normal')
  assert.equal(resolveBatteryTransition('critical', 14, 16).state, 'low')
  assert.deepEqual(
    resolveBatteryTransition('low', 16, 10).eventTypes,
    [AUTOMATIC_EVENT_TYPES.batteryCritical]
  )
})

test('full battery notification uses 95 and 90 percent hysteresis', () => {
  const full = resolveBatteryTransition('normal', 94, 95)
  assert.equal(full.state, 'full')
  assert.deepEqual(full.eventTypes, [AUTOMATIC_EVENT_TYPES.batteryFull])

  assert.equal(resolveBatteryTransition('full', 95, 91).state, 'full')
  assert.equal(resolveBatteryTransition('full', 91, 89).state, 'normal')
})

test('task status normalization supports route states and work progress', () => {
  assert.equal(normalizeTaskState({ route: { state: 'EXECUTING' } }), 'running')
  assert.equal(normalizeTaskState({ route: { state: 'SUCCEEDED' } }), 'completed')
  assert.equal(normalizeTaskState({ route: { state: 'ABORTED' } }), 'failed')
  assert.equal(normalizeTaskState({ workProgress: { percent: 100 } }), 'completed')
})

test('task notifications only emit on meaningful state transitions', () => {
  assert.deepEqual(resolveTaskTransition('unknown', 'running').eventTypes, [])
  assert.deepEqual(resolveTaskTransition('running', 'running').eventTypes, [])
  assert.deepEqual(
    resolveTaskTransition('idle', 'running').eventTypes,
    [AUTOMATIC_EVENT_TYPES.taskStarted]
  )
  assert.deepEqual(
    resolveTaskTransition('running', 'completed').eventTypes,
    [AUTOMATIC_EVENT_TYPES.taskCompleted]
  )
  assert.deepEqual(
    resolveTaskTransition('running', 'failed').eventTypes,
    [AUTOMATIC_EVENT_TYPES.taskFailed]
  )
})
