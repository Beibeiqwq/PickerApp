import test from 'node:test'
import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'
import { mapWorldBounds, projectMapPoint, routeItemZone, zoneColor } from '../utils/routeMap.js'

const fixture = JSON.parse(await readFile(new URL('../../../contracts/route-map/route-map-v1.fixture.json', import.meta.url)))

const map = {
  origin_x: 10,
  origin_y: 20,
  origin_yaw: Math.PI / 2,
  resolution: 1,
  width: 10,
  height: 10,
  route_nodes: [{ x: 10, y: 20, zone: 'charging' }],
  route_edges: [{ points: [[10, 20], [10, 21]], properties: { zone: 'receiving' } }],
  zones: []
}

test('route projection uses map origin and yaw', () => {
  const point = projectMapPoint(map, [10, 20], { width: 100, height: 100 })
  assert.ok(point.x >= 0 && point.x <= 100)
  assert.ok(point.y >= 0 && point.y <= 100)
  assert.ok(mapWorldBounds(map).maxX > mapWorldBounds(map).minX)
})

test('shared fixture has the fields consumed by the map renderer', () => {
  assert.equal(fixture.schema_version, 1)
  assert.equal(fixture.route_nodes[0].color, '#F59E0B')
  assert.equal(fixture.zones[0].properties.opacity, 0.28)
})

test('route colors use top-level and debug property zone values', () => {
  assert.equal(routeItemZone(map.route_nodes[0]), 'charging')
  assert.equal(routeItemZone(map.route_edges[0]), 'receiving')
  assert.equal(zoneColor('charging'), '#F59E0B')
  assert.equal(zoneColor('unknown'), '#526478')
})
