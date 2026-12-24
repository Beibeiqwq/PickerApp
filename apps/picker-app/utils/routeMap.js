export const ZONE_COLORS = Object.freeze({
  charging: '#F59E0B',
  receiving: '#2F93EB',
  unloading: '#D15A5A',
  picking: '#38AD6B',
  public: '#8B7AC0'
})

export const DEFAULT_ROUTE_COLOR = '#526478'
export const FIT_ROUTE_CAMERA = Object.freeze({ zoom: 1, panX: 0, panY: 0, rotation: 0 })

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

export function createMapProjection(map, viewport, camera = FIT_ROUTE_CAMERA) {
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
  const rotation = camera.rotation ?? 0
  return {
    bounds,
    rotateForLandscape,
    scale,
    offsetX: (viewport.width - width * scale) / 2,
    offsetY: (viewport.height - height * scale) / 2,
    zoom: camera.zoom ?? 1,
    panX: camera.panX ?? 0,
    panY: camera.panY ?? 0,
    rotation,
    cosRotation: Math.cos(rotation),
    sinRotation: Math.sin(rotation)
  }
}

function mapImageCorners(map) {
  return [[0, 0], [map.width, 0], [0, map.height], [map.width, map.height]]
    .map(([x, y]) => mapImagePoint(map, x, y))
}

export function projectMapPoint(map, point, viewport, projection = createMapProjection(map, viewport)) {
  const [x, y] = mapPointInView(map, point, projection.rotateForLandscape)
  const centerX = viewport.width / 2
  const centerY = viewport.height / 2
  const fittedX = projection.offsetX + (x - projection.bounds.minX) * projection.scale
  const fittedY = viewport.height - projection.offsetY - (y - projection.bounds.minY) * projection.scale
  const dx = (fittedX - centerX) * projection.zoom
  const dy = (fittedY - centerY) * projection.zoom
  return {
    x: centerX + projection.cosRotation * dx - projection.sinRotation * dy + projection.panX,
    y: centerY + projection.sinRotation * dx + projection.cosRotation * dy + projection.panY,
    scale: projection.scale * projection.zoom
  }
}

export function mapImageTopLeft(map) {
  return mapImagePoint(map, 0, 0)
}

export function mapImagePoint(map, pixelX, pixelY) {
  const mapX = pixelX * map.resolution
  const mapY = (map.height - pixelY) * map.resolution
  return [
    map.origin_x + Math.cos(map.origin_yaw) * mapX - Math.sin(map.origin_yaw) * mapY,
    map.origin_y + Math.sin(map.origin_yaw) * mapX + Math.cos(map.origin_yaw) * mapY
  ]
}

export function projectMapImage(map, viewport, projection) {
  const origin = projectMapPoint(map, mapImagePoint(map, 0, 0), viewport, projection)
  const pixelsPerCell = origin.scale * map.resolution
  const cos = projection.cosRotation * pixelsPerCell
  const sin = projection.sinRotation * pixelsPerCell
  return projection.rotateForLandscape
    ? [-sin, cos, -cos, -sin, origin.x, origin.y]
    : [cos, sin, -sin, cos, origin.x, origin.y]
}

export function moveMapCamera(camera, viewport, { from, to, factor = 1, rotation = 0 }) {
  const zoom = Math.max(0.25, Math.min(12, camera.zoom * factor))
  const ratio = zoom / camera.zoom
  const centerX = viewport.width / 2
  const centerY = viewport.height / 2
  const dx = (from.x - centerX - camera.panX) * ratio
  const dy = (from.y - centerY - camera.panY) * ratio
  const cos = Math.cos(rotation)
  const sin = Math.sin(rotation)
  const nextRotation = (camera.rotation ?? 0) + rotation
  return {
    zoom,
    panX: to.x - centerX - (cos * dx - sin * dy),
    panY: to.y - centerY - (sin * dx + cos * dy),
    rotation: Math.atan2(Math.sin(nextRotation), Math.cos(nextRotation))
  }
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
