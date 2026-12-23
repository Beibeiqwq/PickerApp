import { httpError } from './httpError.js'

export const MAP_BODY_LIMIT = '8mb'
export const MAX_MAP_PIXELS = 5 * 1024 * 1024
const zoneTypes = ['charging', 'receiving', 'unloading', 'picking', 'public']
const idPattern = /^[A-Za-z0-9][A-Za-z0-9_-]{0,63}$/
const mapIdPattern = /^[a-z0-9][a-z0-9_-]{0,63}$/
const isoTime = /^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}(?:[.][0-9]{1,3})?(?:Z|[+-][0-9]{2}:[0-9]{2})$/
const mapFields = 'schema_version map_id frame_id image resolution origin_x origin_y origin_yaw width height route_nodes route_edges zones'

const object = (v) => v !== null && typeof v === 'object' && !Array.isArray(v)
const text = (v, limit = 256) => typeof v === 'string' && v.length <= limit
const id = (v) => (typeof v === 'string' && idPattern.test(v)) || (Number.isSafeInteger(v) && v >= 0)
const meters = (v) => Number.isFinite(v) && Math.abs(v) <= 1e9
const unit = (v) => Number.isFinite(v) && v >= 0 && v <= 1
const point = (v) => Array.isArray(v) && v.length === 2 && v.every(meters)

function requireValue(ok, field) {
  if (!ok) throw httpError(400, '地图契约字段无效：' + field)
}

function keys(value, fields, name) {
  const expected = fields.split(' ')
  requireValue(object(value) && Object.keys(value).length === expected.length && expected.every((key) => Object.hasOwn(value, key)), name)
}

export function assertMapId(value) {
  requireValue(typeof value === 'string' && mapIdPattern.test(value), 'map_id')
}

function assertIdentity(value) {
  requireValue(value.schema_version === 1, 'schema_version')
  assertMapId(value.map_id)
  requireValue(text(value.frame_id, 64) && value.frame_id.trim(), 'frame_id')
}

function assertMetadata(meta) {
  requireValue(Number.isFinite(meta.resolution) && meta.resolution > 0 && meta.resolution <= 1000, 'resolution')
  requireValue([meta.origin_x, meta.origin_y, meta.origin_yaw].every(meters), 'origin')
  requireValue([meta.width, meta.height].every((v) => Number.isSafeInteger(v) && v > 0 && v <= 8192), 'width/height')
  if (meta.width * meta.height > MAX_MAP_PIXELS || Buffer.byteLength(JSON.stringify(meta)) > 1024 * 1024) {
    throw httpError(413, '地图尺寸或元数据超过限制')
  }
}

function validateRouteItems(items, name, maximum, validate) {
  requireValue(Array.isArray(items) && items.length <= maximum, name)
  const ids = new Set()
  for (const item of items) {
    const value = validate(item)
    requireValue(!ids.has(String(value)), name + '.id 重复')
    ids.add(String(value))
  }
  return ids
}

function assertRouteItem(item, fields, name) {
  keys(item, fields, name)
  requireValue(id(item.id) && text(item.name) && /^#[0-9A-Fa-f]{6}$/.test(item.color) && object(item.properties), name)
  requireValue(item.zone === null || zoneTypes.includes(item.zone), name + '.zone')
  // Preserve the original debug properties with the static resource only.
  requireValue(Buffer.byteLength(JSON.stringify(item.properties)) <= 8192, name + '.properties')
}

function assertNode(node) {
  assertRouteItem(node, 'id x y name zone color properties', 'route_node')
  requireValue(meters(node.x) && meters(node.y), 'route_node 坐标')
  return node.id
}

function assertEdge(edge, nodes) {
  assertRouteItem(edge, 'id start_id end_id points name zone color properties', 'route_edge')
  requireValue([edge.start_id, edge.end_id].every((v) => id(v) && nodes.has(String(v))), 'route_edge 端点')
  requireValue(Array.isArray(edge.points) && edge.points.length >= 2 && edge.points.length <= 10000 && edge.points.every(point), 'route_edge.points')
  return edge.id
}

function assertZone(zone) {
  keys(zone, 'type geometry properties', 'Zone Feature')
  requireValue(zone.type === 'Feature', 'Zone Feature.type')
  keys(zone.properties, 'id name zone color opacity', 'Zone properties')
  const { id: zoneId, name, zone: type, color, opacity } = zone.properties
  requireValue(typeof zoneId === 'string' && idPattern.test(zoneId) && text(name) && zoneTypes.includes(type), 'Zone id/name/zone')
  requireValue(Array.isArray(color) && color.length === 3 && color.every(unit) && unit(opacity), 'Zone color/opacity')
  keys(zone.geometry, 'type coordinates', 'Zone geometry')
  const { coordinates, type: geometryType } = zone.geometry
  requireValue(geometryType === 'Polygon' && Array.isArray(coordinates) && coordinates.length >= 1 && coordinates.length <= 16, 'Zone Polygon')
  for (const ring of coordinates) {
    requireValue(Array.isArray(ring) && ring.length >= 4 && ring.length <= 10000 && ring.every(point), 'Zone Polygon ring')
    requireValue(ring[0][0] === ring.at(-1)[0] && ring[0][1] === ring.at(-1)[1], 'Zone Polygon ring 未闭合')
  }
  return zoneId
}

export function validateMapUpload(map) {
  keys(map, mapFields, '地图包')
  assertIdentity(map)
  const { image, ...meta } = map
  assertMetadata(meta)
  keys(image, 'mime_type data_base64', '地图图像')
  requireValue(image.mime_type === 'image/x-portable-graymap' && text(image.data_base64, MAP_BODY_LIMIT_BYTES) && image.data_base64.length > 0, '地图图像编码')
  const nodes = validateRouteItems(meta.route_nodes, 'route_nodes', 5000, assertNode)
  validateRouteItems(meta.route_edges, 'route_edges', 10000, (edge) => assertEdge(edge, nodes))
  validateRouteItems(meta.zones, 'zones', 100, assertZone)
  return { meta, image }
}

const MAP_BODY_LIMIT_BYTES = 8 * 1024 * 1024

export function validateRouteVisualization(value) {
  keys(value, 'schema_version map_id pose_valid frame_id x y yaw updated_at zone_ids nearest_edge', 'route_visualization')
  assertIdentity(value)
  requireValue(typeof value.updated_at === 'string' && isoTime.test(value.updated_at) && Number.isFinite(Date.parse(value.updated_at)), 'route_visualization.updated_at')
  const { pose_valid: valid, x, y, yaw, zone_ids: zones, nearest_edge: edge } = value
  requireValue(typeof valid === 'boolean', 'pose_valid')
  requireValue(Array.isArray(zones) && zones.length <= 64 && zones.every((v) => typeof v === 'string' && idPattern.test(v)) && new Set(zones).size === zones.length, 'zone_ids')
  if (!valid) {
    requireValue(x === null && y === null && yaw === null && zones.length === 0 && edge === null, '无效位姿的数据')
    return
  }
  requireValue([x, y, yaw].every(meters), 'route_visualization 位姿')
  if (edge !== null) {
    keys(edge, 'edge_id name distance_m projection_x projection_y', 'nearest_edge')
    requireValue(id(edge.edge_id) && text(edge.name) && [edge.distance_m, edge.projection_x, edge.projection_y].every(meters) && edge.distance_m >= 0, 'nearest_edge')
  }
}

export function validateStatusRouteData(status) {
  const staticFields = ['route_map', 'map', 'image', 'map_package', 'route_nodes', 'route_edges', 'zones']
  requireValue(object(status), 'status')
  for (const field of staticFields) {
    requireValue(!Object.hasOwn(status, field) && !Object.hasOwn(status.route ?? {}, field), '车辆状态不得携带静态地图 ' + field)
  }
  if (Object.hasOwn(status, 'route_visualization')) validateRouteVisualization(status.route_visualization)
}
