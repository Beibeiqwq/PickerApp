import test from 'node:test'
import assert from 'node:assert/strict'
import { mkdtemp, rm } from 'node:fs/promises'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { createRouteMapStore } from '../src/services/routeMapStore.js'

test('route map store keeps the vehicle map private and replaces versions atomically', async () => {
  const root = await mkdtemp(join(tmpdir(), 'picker-route-map-'))
  try {
    const store = createRouteMapStore(root)
    const metadata = {
      schema_version: 1,
      map_id: 'demo_map_v1',
      frame_id: 'map',
      resolution: 0.05,
      origin_x: 0,
      origin_y: 0,
      origin_yaw: 0,
      width: 1,
      height: 1,
      route_nodes: [],
      route_edges: [],
      zones: []
    }
    const png = Buffer.from('png')
    await store.put('vehicle-a', metadata, png)
    assert.equal((await store.get('vehicle-a', 'demo_map_v1')).png.toString(), 'png')
    await assert.rejects(() => store.get('vehicle-b', 'demo_map_v1'), /不存在/)
    await assert.rejects(() => store.put('vehicle-a', { ...metadata, frame_id: 'odom' }, png), /内容已变化/)
    await store.put('vehicle-a', { ...metadata, map_id: 'demo_map_v2' }, Buffer.from('png2'))
    await assert.rejects(() => store.get('vehicle-a', 'demo_map_v1'), /不存在/)
  } finally {
    await rm(root, { recursive: true, force: true })
  }
})
