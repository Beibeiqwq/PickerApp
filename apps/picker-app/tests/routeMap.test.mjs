import test from 'node:test'
import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'
import { createMapProjection, mapImageTopLeft, mapWorldBounds, moveMapCamera, projectMapImage, projectMapPoint, routeItemZone, routeLabelNodeIds, zoneColor } from '../utils/routeMap.js'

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
  const viewport = { width: 100, height: 100 }
  const point = projectMapPoint(map, [10, 20], viewport)
  assert.ok(point.x >= 0 && point.x <= 100)
  assert.ok(point.y >= 0 && point.y <= 100)
  assert.equal(mapWorldBounds(map).maxX - mapWorldBounds(map).minX, 1)
})

test('route projection crops unused occupancy-map area and frames the road network', () => {
  const warehouseMap = {
    ...map,
    origin_x: -35.1,
    origin_y: -3.15,
    origin_yaw: 0,
    width: 1077,
    height: 1535,
    resolution: 0.05,
    route_nodes: [
      { id: 1, x: 3, y: 0 },
      { id: 2, x: -10, y: 30 },
      { id: 3, x: -22, y: 66 }
    ],
    route_edges: [{ start_id: 1, end_id: 3, points: [[3, 0], [-22, 66]] }],
    zones: []
  }
  const viewport = { width: 1000, height: 400 }
  const routeBounds = mapWorldBounds(warehouseMap, true)
  const projection = createMapProjection(warehouseMap, viewport)
  const routeWidthOnScreen = (routeBounds.maxX - routeBounds.minX) * projection.scale
  const routeHeightOnScreen = (routeBounds.maxY - routeBounds.minY) * projection.scale

  assert.equal(projection.rotateForLandscape, true)
  assert.ok(routeWidthOnScreen / viewport.width > 0.7)
  assert.ok(routeHeightOnScreen / viewport.height > 0.7)
})

test('map raster and route points stay aligned when the map has a yaw', () => {
  const viewport = { width: 300, height: 200 }
  const projection = createMapProjection(map, viewport)
  const topLeft = projectMapPoint(map, mapImageTopLeft(map), viewport, projection)
  const topRight = projectMapPoint(map, [0, 30], viewport, projection)
  const bottomLeft = projectMapPoint(map, [10, 20], viewport, projection)

  assert.equal(projection.rotateForLandscape, false)
  assert.ok(topRight.x > topLeft.x)
  assert.ok(Math.abs(topRight.y - topLeft.y) < 1e-9)
  assert.ok(Math.abs(bottomLeft.x - topLeft.x) < 1e-9)
  assert.ok(bottomLeft.y > topLeft.y)
})

test('raster transform matches route coordinates with camera zoom and pan', () => {
  const viewport = { width: 300, height: 200 }
  const projection = createMapProjection(map, viewport, { zoom: 1.8, panX: 17, panY: -9 })
  const [a, b, c, d, e, f] = projectMapImage(map, viewport, projection)
  const imagePoint = (x, y) => ({ x: a * x + c * y + e, y: b * x + d * y + f })
  const corners = [
    [0, 0, mapImageTopLeft(map)],
    [map.width, 0, [0, 30]],
    [0, map.height, [10, 20]]
  ]

  corners.forEach(([pixelX, pixelY, worldPoint]) => {
    const expected = projectMapPoint(map, worldPoint, viewport, projection)
    const actual = imagePoint(pixelX, pixelY)
    assert.ok(Math.abs(actual.x - expected.x) < 1e-9)
    assert.ok(Math.abs(actual.y - expected.y) < 1e-9)
  })
})

test('landscape raster transform rotates the image to match route coordinates', () => {
  const portraitMap = { ...map, origin_yaw: 0, width: 2, height: 10 }
  const viewport = { width: 300, height: 200 }
  const projection = createMapProjection(portraitMap, viewport)
  const [a, b, c, d, e, f] = projectMapImage(portraitMap, viewport, projection)
  const bottomLeft = projectMapPoint(portraitMap, [portraitMap.origin_x, portraitMap.origin_y], viewport, projection)
  const topLeft = projectMapPoint(portraitMap, mapImageTopLeft(portraitMap), viewport, projection)
  const actualTopLeft = { x: e, y: f }
  const actualBottomLeft = { x: c * portraitMap.height + e, y: d * portraitMap.height + f }

  assert.ok(Math.abs(actualTopLeft.x - topLeft.x) < 1e-9)
  assert.ok(Math.abs(actualTopLeft.y - topLeft.y) < 1e-9)
  assert.ok(Math.abs(actualBottomLeft.x - bottomLeft.x) < 1e-9)
  assert.ok(Math.abs(actualBottomLeft.y - bottomLeft.y) < 1e-9)
})

test('camera zoom keeps the pointer anchor fixed and drag follows the pointer', () => {
  const viewport = { width: 300, height: 200 }
  const anchor = { x: 105, y: 74 }
  const camera = moveMapCamera({ zoom: 1, panX: 0, panY: 0 }, viewport, {
    from: anchor,
    to: anchor,
    factor: 2
  })
  const pointAtAnchor = {
    x: viewport.width / 2 + (anchor.x - viewport.width / 2) * camera.zoom + camera.panX,
    y: viewport.height / 2 + (anchor.y - viewport.height / 2) * camera.zoom + camera.panY
  }

  assert.deepEqual(pointAtAnchor, anchor)
  const draggedCamera = moveMapCamera(camera, viewport, {
    from: anchor,
    to: { x: 125, y: 94 }
  })
  assert.deepEqual(draggedCamera, { ...camera, panX: camera.panX + 20, panY: camera.panY + 20 })
})

test('rotating and zooming a tall map moves the raster and its world points around the same anchor', () => {
  const portraitMap = { ...map, width: 2, height: 10 }
  const viewport = { width: 300, height: 200 }
  const originalCamera = { zoom: 1.2, panX: 17, panY: 6, rotation: 0.3 }
  const original = createMapProjection(portraitMap, viewport, originalCamera)
  const worldAnchor = mapImageTopLeft(portraitMap)
  const from = projectMapPoint(portraitMap, worldAnchor, viewport, original)
  const to = { x: from.x + 15, y: from.y - 10 }
  const camera = moveMapCamera(originalCamera, viewport, { from, to, factor: 1.4, rotation: Math.PI / 3 })
  const projection = createMapProjection(portraitMap, viewport, camera)
  const anchor = projectMapPoint(portraitMap, worldAnchor, viewport, projection)
  const corner = projectMapPoint(portraitMap, [0, 22], viewport, projection)
  const [a, b, , , e, f] = projectMapImage(portraitMap, viewport, projection)

  assert.ok(Math.abs(anchor.x - to.x) < 1e-9)
  assert.ok(Math.abs(anchor.y - to.y) < 1e-9)
  assert.ok(Math.abs(projection.rotation - (0.3 + Math.PI / 3)) < 1e-9)
  assert.ok(Math.abs(e + a * portraitMap.width - corner.x) < 1e-9)
  assert.ok(Math.abs(f + b * portraitMap.width - corner.y) < 1e-9)
})

test('portrait maps rotate to use a landscape viewport', () => {
  const portraitMap = {
    ...map,
    origin_yaw: 0,
    width: 2,
    height: 10
  }
  const viewport = { width: 300, height: 200 }
  const projection = createMapProjection(portraitMap, viewport)
  const topLeft = projectMapPoint(portraitMap, mapImageTopLeft(portraitMap), viewport, projection)
  const topRight = projectMapPoint(portraitMap, [12, 30], viewport, projection)
  const bottomLeft = projectMapPoint(portraitMap, [0, 0], viewport, projection)

  assert.equal(projection.rotateForLandscape, true)
  assert.ok(bottomLeft.x < topLeft.x)
  assert.ok(Math.abs(topLeft.x - topRight.x) < 1e-9)
  assert.ok(topRight.y > topLeft.y)
})

test('route labels keep endpoints and junctions while hiding pass-through nodes', () => {
  const labelMap = {
    route_nodes: [1, 2, 3, 4, 5, 6].map((id) => ({ id })),
    route_edges: [
      { start_id: 1, end_id: 2 },
      { start_id: 2, end_id: 3 },
      { start_id: 2, end_id: 4 },
      { start_id: 3, end_id: 5 },
      { start_id: 5, end_id: 6 }
    ]
  }

  assert.deepEqual([...routeLabelNodeIds(labelMap)], ['1', '2', '4', '6'])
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
