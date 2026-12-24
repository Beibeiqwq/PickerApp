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
  const imageWidth = map.width * map.resolution
  const imageHeight = map.height * map.resolution
  const cos = Math.cos(map.origin_yaw)
  const sin = Math.sin(map.origin_yaw)
  const imageCorners = [[0, 0], [imageWidth, 0], [0, imageHeight], [imageWidth, imageHeight]]
  imageCorners.forEach(([x, y]) => {
    points.push([map.origin_x + cos * x - sin * y, map.origin_y + sin * x + cos * y])
  })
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
  const bounds = mapWorldBounds(map, rotateForLandscape)
  const width = Math.max(1, bounds.maxX - bounds.minX)
  const height = Math.max(1, bounds.maxY - bounds.minY)
  const padding = Math.min(28, viewport.width * 0.06, viewport.height * 0.06)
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
