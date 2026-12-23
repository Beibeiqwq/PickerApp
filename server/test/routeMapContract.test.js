import test from 'node:test'
import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'
import { validateMapUpload, validateRouteVisualization } from '../src/utils/routeMapContract.js'
import { routeMapPng } from '../src/utils/routeMapPng.js'

const fixture = JSON.parse(await readFile(new URL('../../contracts/route-map/route-map-v1.fixture.json', import.meta.url)))

test('shared route map fixture validates and converts to PNG', () => {
  const { meta, image } = validateMapUpload(fixture)
  const png = routeMapPng(image.data_base64, meta)
  assert.deepEqual(meta.map_id, 'demo_map_v1')
  assert.equal(png.subarray(0, 8).toString('hex'), '89504e470d0a1a0a')
})

test('invalid pose has no coordinates or nearest edge', () => {
  assert.doesNotThrow(() => validateRouteVisualization({
    schema_version: 1,
    map_id: 'demo_map_v1',
    pose_valid: false,
    frame_id: 'map',
    x: null,
    y: null,
    yaw: null,
    updated_at: '2026-12-23T08:00:00Z',
    zone_ids: [],
    nearest_edge: null
  }))
})

test('route map rejects a local path as map id', () => {
  assert.throws(() => validateMapUpload({ ...fixture, map_id: '/tmp/map.yaml' }), /map_id/)
})

test('route map rejects oversized dimensions before writing resources', () => {
  assert.throws(() => validateMapUpload({ ...fixture, width: 8192, height: 8192 }), /尺寸|限制/)
})
