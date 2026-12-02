import assert from 'node:assert/strict'
import test from 'node:test'
import { isVehicleOnline, vehicleOnlineRemainingMs } from '../src/utils/vehicleOnline.js'

test('车辆在上报后满 30 秒时转为离线', () => {
  const now = Date.parse('2026-12-02T12:00:00Z')
  assert.equal(isVehicleOnline(new Date(now - 15_000), now), true)
  assert.equal(vehicleOnlineRemainingMs(new Date(now - 29_999), now), 1)
  assert.equal(isVehicleOnline(new Date(now - 30_000), now), false)
  assert.equal(vehicleOnlineRemainingMs(new Date(now - 30_001), now), 0)
  assert.equal(isVehicleOnline(null, now), false)
  assert.equal(isVehicleOnline('invalid', now), false)
})
