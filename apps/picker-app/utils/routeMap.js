export const ZONE_COLORS = Object.freeze({
  charging: '#F59E0B',
  receiving: '#2F93EB',
  unloading: '#D15A5A',
  picking: '#38AD6B',
  public: '#8B7AC0'
})

export const DEFAULT_ROUTE_COLOR = '#526478'

export function mapWorldBounds(map) {
  const points = []
  map.route_nodes.forEach((node) => points.push([node.x, node.y]))
  map.route_edges.forEach((edge) => edge.points.forEach((point) => points.push(point)))
  map.zones.forEach((feature) => feature.geometry.coordinates.forEach((ring) => ring.forEach((point) => points.push(point))))
  const cos = Math.cos(map.origin_yaw)
  const sin = Math.sin(map.origin_yaw)
  const imageCorners = [[0, 0], [map.width * map.resolution, 0], [0, map.height * map.resolution], [map.width * map.resolution, map.height * map.resolution]]
  imageCorners.forEach(([x, y]) => points.push([map.origin_x + cos * x - sin * y, map.origin_y + sin * x + cos * y]))
  const values = points.reduce((bounds, [x, y]) => ({
    minX: Math.min(bounds.minX, x), minY: Math.min(bounds.minY, y), maxX: Math.max(bounds.maxX, x), maxY: Math.max(bounds.maxY, y)
  }), { minX: Infinity, minY: Infinity, maxX: -Infinity, maxY: -Infinity })
  return values
}

export function projectMapPoint(map, point, viewport, bounds = mapWorldBounds(map)) {
  const [x, y] = point
  const cos = Math.cos(map.origin_yaw)
  const sin = Math.sin(map.origin_yaw)
  const deltaX = x - map.origin_x
  const deltaY = y - map.origin_y
  const worldX = deltaX * cos + deltaY * sin + map.origin_x
  const worldY = -deltaX * sin + deltaY * cos + map.origin_y
  const width = Math.max(1, bounds.maxX - bounds.minX)
  const height = Math.max(1, bounds.maxY - bounds.minY)
  const scale = Math.min(viewport.width / width, viewport.height / height) * 0.9
  const offsetX = (viewport.width - width * scale) / 2
  const offsetY = (viewport.height - height * scale) / 2
  return { x: offsetX + (worldX - bounds.minX) * scale, y: viewport.height - offsetY - (worldY - bounds.minY) * scale, scale }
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
