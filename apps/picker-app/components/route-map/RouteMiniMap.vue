<template>
  <view class="route-map-card">
    <view class="route-map-header">
      <text class="ux-section-title">路网 Debug</text>
      <text class="route-map-state" :class="stateTone">{{ stateText }}</text>
    </view>
    <canvas v-if="hasMap" canvas-id="route-mini-map" id="route-mini-map" class="route-map-canvas" width="640" :height="canvasHeight" :style="{ height: canvasHeight + 'px' }"></canvas>
    <view v-else class="route-map-empty">{{ stateText }}</view>
    <view class="route-map-legend">
      <view v-for="item in legend" :key="item.label" class="route-map-legend-item">
        <view class="route-map-swatch" :style="{ backgroundColor: item.color }"></view>
        <text>{{ item.label }}</text>
      </view>
      <view class="route-map-legend-item"><view class="route-map-swatch route-map-vehicle-swatch"></view><text>车辆</text></view>
    </view>
    <view class="route-map-details">
      <text>所在 Zone {{ zoneText }}</text>
      <text>最近边 {{ edgeText }}</text>
      <text>距离 {{ distanceText }}</text>
    </view>
  </view>
</template>

<script setup>
import { computed, nextTick, onMounted, onUnmounted, ref, watch } from 'vue'
import { fetchVehicleRouteMap, fetchVehicleRouteMapImage } from '../../services/vehicleApi'
import { ROUTE_ZONE_COLORS } from '../../services/statusApi'
import { mapWorldBounds, projectMapPoint, routeItemColor, routeItemZone, zoneColor, DEFAULT_ROUTE_COLOR } from '../../utils/routeMap'

const props = defineProps({
  vehicleId: { type: String, required: true },
  status: { type: Object, required: true },
  streamConnected: { type: Boolean, default: false }
})

const map = ref(null)
const mapImage = ref('')
const loading = ref(false)
const canvasHeight = 260
let canvas = null
let requestVersion = 0

const visualization = computed(() => props.status.route_visualization || {})
const hasMap = computed(() => Boolean(map.value && visualization.value.map_id && map.value.map_id === visualization.value.map_id))
const stateText = computed(() => {
  if (!props.streamConnected) return '状态连接已断开'
  if (!visualization.value.map_id) return '车辆未提供地图'
  if (loading.value) return '地图加载中'
  if (!map.value) return '无地图包'
  if (map.value.map_id !== visualization.value.map_id) return '地图版本不匹配'
  if (isExpired.value) return '定位数据已过期'
  if (!visualization.value.pose_valid) return '无定位'
  if (!visualization.value.zone_ids?.length) return '未命中 Zone'
  return '已定位'
})
const isExpired = computed(() => {
  const time = Date.parse(visualization.value.updated_at || '')
  return Number.isFinite(time) && Date.now() - time > 15_000
})
const stateTone = computed(() => stateText.value === '已定位' ? 'ok' : 'warn')
const zoneText = computed(() => {
  const ids = visualization.value.zone_ids || []
  if (!ids.length) return '未归属区域'
  const names = (map.value?.zones || []).filter((item) => ids.includes(item.properties?.id)).map((item) => item.properties.name)
  return names.length ? names.join('、') : ids.join('、')
})
const edgeText = computed(() => {
  const edge = visualization.value.nearest_edge
  return edge ? String(edge.edge_id) + ' / ' + (edge.name || '未命名') : '暂无最近路网线'
})
const distanceText = computed(() => {
  const distance = visualization.value.nearest_edge?.distance_m
  return Number.isFinite(Number(distance)) ? Number(distance).toFixed(2) + ' m' : '-'
})
const zoneLabels = { charging: '充电区', receiving: '接收区', unloading: '卸货区', picking: '拣选区', public: '公共区' }
const legend = computed(() => Object.entries(ROUTE_ZONE_COLORS).map(([key, color]) => ({ label: zoneLabels[key] || key, color })))

watch(() => visualization.value.map_id, loadMap, { immediate: true })
watch(() => [props.status.route_visualization, map.value], draw, { deep: true })
onMounted(() => { canvas = uni.createCanvasContext('route-mini-map'); nextTick(draw) })
onUnmounted(() => { requestVersion += 1 })

async function loadMap(mapId) {
  requestVersion += 1
  const version = requestVersion
  map.value = null
  mapImage.value = ''
  if (!mapId || !props.vehicleId) return
  loading.value = true
  try {
    const [metadata, image] = await Promise.all([
      fetchVehicleRouteMap(props.vehicleId, mapId),
      fetchVehicleRouteMapImage(props.vehicleId, mapId)
    ])
    if (version !== requestVersion || metadata.map_id !== mapId) return
    map.value = metadata
    mapImage.value = image
  } catch (error) {
    if (version === requestVersion) map.value = null
  } finally {
    if (version === requestVersion) loading.value = false
  }
}

function draw() {
  if (!canvas || !hasMap.value) return
  const currentMap = map.value
  const viewport = { width: 640, height: canvasHeight }
  const bounds = mapWorldBounds(currentMap)
  canvas.setFillStyle('#F5F7FA')
  canvas.fillRect(0, 0, viewport.width, viewport.height)
  drawImage(currentMap, bounds, viewport)
  currentMap.zones.forEach((zone) => drawZone(zone, bounds, viewport))
  currentMap.route_edges.forEach((edge) => drawEdge(edge, bounds, viewport, String(edge.id) === String(visualization.value.nearest_edge?.edge_id)))
  currentMap.route_nodes.forEach((node) => drawNode(node, bounds, viewport))
  drawVehicle(bounds, viewport)
  canvas.draw()
}

function drawImage(currentMap, bounds, viewport) {
  if (!mapImage.value || typeof canvas.drawImage !== 'function') return
  const origin = projectMapPoint(currentMap, [currentMap.origin_x, currentMap.origin_y], viewport, bounds)
  const axis = projectMapPoint(currentMap, [
    currentMap.origin_x + Math.cos(currentMap.origin_yaw) * currentMap.resolution,
    currentMap.origin_y + Math.sin(currentMap.origin_yaw) * currentMap.resolution
  ], viewport, bounds)
  const scale = Math.hypot(axis.x - origin.x, axis.y - origin.y) / currentMap.resolution
  canvas.save()
  canvas.translate(origin.x, origin.y)
  canvas.rotate(-currentMap.origin_yaw)
  canvas.scale(scale, -scale)
  canvas.drawImage(mapImage.value, 0, 0, currentMap.width * currentMap.resolution, currentMap.height * currentMap.resolution)
  canvas.restore()
}

function drawZone(zone, bounds, viewport) {
  const ring = zone.geometry.coordinates[0]
  canvas.beginPath()
  ring.forEach(([x, y], index) => {
    const point = projectMapPoint(map.value, [x, y], viewport, bounds)
    if (index === 0) canvas.moveTo(point.x, point.y)
    else canvas.lineTo(point.x, point.y)
  })
  canvas.setFillStyle(toRgba(zoneColor(zone.properties.zone), zone.properties.opacity))
  canvas.fill()
}

function drawEdge(edge, bounds, viewport, highlighted) {
  canvas.beginPath()
  edge.points.forEach(([x, y], index) => {
    const point = projectMapPoint(map.value, [x, y], viewport, bounds)
    if (index === 0) canvas.moveTo(point.x, point.y)
    else canvas.lineTo(point.x, point.y)
  })
  canvas.setStrokeStyle(highlighted ? '#111827' : routeItemColor(edge))
  canvas.setLineWidth(highlighted ? 5 : 3)
  canvas.stroke()
}

function drawNode(node, bounds, viewport) {
  const point = projectMapPoint(map.value, [node.x, node.y], viewport, bounds)
  canvas.beginPath()
  canvas.arc(point.x, point.y, 5, 0, Math.PI * 2)
  canvas.setFillStyle(routeItemColor(node))
  canvas.fill()
  if (node.name) {
    canvas.setFillStyle(DEFAULT_ROUTE_COLOR)
    canvas.setFontSize(11)
    canvas.fillText(node.name, point.x + 7, point.y - 7)
  }
}

function drawVehicle(bounds, viewport) {
  const pose = visualization.value
  if (isExpired.value || !pose.pose_valid || !Number.isFinite(Number(pose.x))) return
  const point = projectMapPoint(map.value, [pose.x, pose.y], viewport, bounds)
  const angle = -Number(pose.yaw || 0) + Math.PI / 2
  canvas.save()
  canvas.translate(point.x, point.y)
  canvas.rotate(angle)
  canvas.beginPath()
  canvas.moveTo(0, -12)
  canvas.lineTo(8, 9)
  canvas.lineTo(0, 5)
  canvas.lineTo(-8, 9)
  canvas.closePath()
  canvas.setFillStyle('#E54545')
  canvas.fill()
  canvas.restore()
}

function toRgba(hex, opacity) {
  const value = hex.replace('#', '')
  return 'rgba(' + parseInt(value.slice(0, 2), 16) + ', ' + parseInt(value.slice(2, 4), 16) + ', ' + parseInt(value.slice(4, 6), 16) + ', ' + opacity + ')'
}
</script>

<style scoped>
.route-map-card { margin-top: 24rpx; padding: 24rpx; border-radius: 24rpx; background: #fff; box-shadow: 0 12rpx 30rpx rgba(37, 52, 74, .08); }
.route-map-header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 16rpx; }
.route-map-state { font-size: 24rpx; color: #8A5A00; }
.route-map-state.ok { color: #187A4B; }
.route-map-canvas { width: 100%; background: #F5F7FA; border-radius: 16rpx; }
.route-map-empty { height: 260px; display: flex; align-items: center; justify-content: center; color: #6B7280; background: #F5F7FA; border-radius: 16rpx; font-size: 26rpx; }
.route-map-legend { display: flex; flex-wrap: wrap; gap: 16rpx; margin-top: 16rpx; color: #667085; font-size: 22rpx; }
.route-map-legend-item { display: flex; align-items: center; gap: 6rpx; }
.route-map-swatch { width: 18rpx; height: 18rpx; border-radius: 50%; }
.route-map-vehicle-swatch { background: #E54545; }
.route-map-details { display: flex; flex-direction: column; gap: 6rpx; margin-top: 16rpx; color: #475467; font-size: 24rpx; }
</style>
