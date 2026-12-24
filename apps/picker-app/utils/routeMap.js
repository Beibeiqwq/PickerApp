export const ZONE_COLORS = Object.freeze({
  charging: '#F59E0B',
  receiving: '#2F93EB',
  unloading: '#D15A5A',
  picking: '#38AD6B',
  public: '#8B7AC0'
})

export const DEFAULT_ROUTE_COLOR = '#526478'

export function mapWorldBounds(map, rotateForLandscape = false) {
  const points = []
  map.route_nodes.forEach((node) => points.push([node.x, node.y]))
  map.route_edges.forEach((edge) => edge.points.forEach((point) => points.push(point)))
  map.zones.forEach((feature) => feature.geometry.coordinates.forEach((ring) => ring.forEach((point) => points.push(point))))
  if (points.length === 0) points.push(...mapImageCorners(map))
  return points.reduce((bounds, point) => {
    const [x, y] = mapPointInView(map, point, rotateForLandscape)
    return {
      minX: Math.min(bounds.minX, x),
      minY: Math.min(bounds.minY, y),
      maxX: Math.max(bounds.maxX, x),
      maxY: Math.max(bounds.maxY, y)
    }
  }, { minX: Infinity, minY: Infinity, maxX: -Infinity, maxY: -Infinity })
}

export function createMapProjection(map, viewport) {
  const rotateForLandscape = viewport.width > viewport.height && map.height > map.width
  const routeBounds = mapWorldBounds(map, rotateForLandscape)
  const routeWidth = Math.max(1, routeBounds.maxX - routeBounds.minX)
  const routeHeight = Math.max(1, routeBounds.maxY - routeBounds.minY)
  const mapPaddingX = Math.max(0.5, routeWidth * 0.08)
  const mapPaddingY = Math.max(0.5, routeHeight * 0.08)
  const bounds = {
    minX: routeBounds.minX - mapPaddingX,
    minY: routeBounds.minY - mapPaddingY,
    maxX: routeBounds.maxX + mapPaddingX,
    maxY: routeBounds.maxY + mapPaddingY
  }
  const width = bounds.maxX - bounds.minX
  const height = bounds.maxY - bounds.minY
  const padding = Math.min(24, viewport.width * 0.035, viewport.height * 0.07)
  const scale = Math.min(
    Math.max(1, viewport.width - padding * 2) / width,
    Math.max(1, viewport.height - padding * 2) / height
  )
  return {
    bounds,
    rotateForLandscape,
    scale,
    offsetX: (viewport.width - width * scale) / 2,
    offsetY: (viewport.height - height * scale) / 2
  }
}

function mapImageCorners(map) {
  const width = map.width * map.resolution
  const height = map.height * map.resolution
  const cos = Math.cos(map.origin_yaw)
  const sin = Math.sin(map.origin_yaw)
  return [[0, 0], [width, 0], [0, height], [width, height]].map(([x, y]) => [
    map.origin_x + cos * x - sin * y,
    map.origin_y + sin * x + cos * y
  ])
}

export function projectMapPoint(map, point, viewport, projection = createMapProjection(map, viewport)) {
  const [x, y] = mapPointInView(map, point, projection.rotateForLandscape)
  return {
    x: projection.offsetX + (x - projection.bounds.minX) * projection.scale,
    y: viewport.height - projection.offsetY - (y - projection.bounds.minY) * projection.scale,
    scale: projection.scale
  }
}

export function mapImageTopLeft(map) {
  const imageHeight = map.height * map.resolution
  return [
    map.origin_x - Math.sin(map.origin_yaw) * imageHeight,
    map.origin_y + Math.cos(map.origin_yaw) * imageHeight
  ]
}

export function routeLabelNodeIds(map) {
  const degree = new Map()
  map.route_edges.forEach((edge) => {
    const startId = String(edge.start_id)
    const endId = String(edge.end_id)
    degree.set(startId, (degree.get(startId) || 0) + 1)
    degree.set(endId, (degree.get(endId) || 0) + 1)
  })
  return new Set(map.route_nodes
    .filter((node) => (degree.get(String(node.id)) || 0) !== 2)
    .map((node) => String(node.id)))
}

function mapPointInView(map, [x, y], rotateForLandscape) {
  const deltaX = x - map.origin_x
  const deltaY = y - map.origin_y
  const mapX = deltaX * Math.cos(map.origin_yaw) + deltaY * Math.sin(map.origin_yaw)
  const mapY = -deltaX * Math.sin(map.origin_yaw) + deltaY * Math.cos(map.origin_yaw)
  return rotateForLandscape ? [mapY, -mapX] : [mapX, mapY]
}

export function zoneColor(zone) {
  return ZONE_COLORS[zone] || DEFAULT_ROUTE_COLOR
}

export function routeItemZone(item) {
  return item.zone || item.properties?.zone || null
}

export function routeItemColor(item) {
  return item.color || zoneColor(routeItemZone(item))
}
