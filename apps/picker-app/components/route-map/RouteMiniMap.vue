<template>
  <view class="route-map-card">
    <view class="route-map-header">
      <text class="ux-section-title">路网 Debug</text>
      <text class="route-map-state" :class="stateTone">{{ stateText }}</text>
    </view>
    <!-- #ifdef H5 -->
    <view v-if="hasMap" class="route-map-viewport" :style="{ height: canvasHeight + 'px' }">
      <view ref="mapSurface" class="route-map-surface"></view>
      <view class="route-map-controls">
        <button class="route-map-control" aria-label="放大地图" @click.stop="changeZoom(1.25)">＋</button>
        <button class="route-map-control" aria-label="缩小地图" @click.stop="changeZoom(0.8)">−</button>
        <button class="route-map-control" aria-label="逆时针旋转地图" title="逆时针旋转 15°，也可按住右键拖动地图" @click.stop="rotateMap(-1)">↶</button>
        <button class="route-map-control" aria-label="顺时针旋转地图" title="顺时针旋转 15°，也可按住右键拖动地图" @click.stop="rotateMap(1)">↷</button>
        <button class="route-map-fit" @click.stop="fitMap">适应路网</button>
      </view>
    </view>
    <!-- #endif -->
    <!-- #ifndef H5 -->
    <canvas v-if="hasMap" canvas-id="route-mini-map" id="route-mini-map" class="route-map-canvas" :width="canvasWidth" :height="canvasHeight" :style="{ height: canvasHeight + 'px' }"></canvas>
    <!-- #endif -->
    <view v-else class="route-map-empty">{{ stateText }}</view>
    <view class="route-map-legend">
      <view v-for="item in legend" :key="item.label" class="route-map-legend-item">
        <view class="route-map-swatch" :class="item.shape" :style="{ backgroundColor: item.color }"></view>
        <text>{{ item.label }}</text>
      </view>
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
import { createMapProjection, mapImageTopLeft, projectMapImage, projectMapPoint, routeLabelNodeIds, zoneColor, ZONE_COLORS, DEFAULT_ROUTE_COLOR } from '../../utils/routeMap'
// #ifdef H5
import { mountRouteMapViewport } from '../../utils/routeMapViewport'
// #endif

const props = defineProps({
  vehicleId: { type: String, required: true },
  status: { type: Object, required: true },
  streamConnected: { type: Boolean, default: false }
})

const map = ref(null)
const mapImage = ref('')
const loading = ref(false)
const canvasWidth = ref(640)
// #ifdef H5
const mapSurface = ref(null)
// #endif
const canvasHeight = computed(() => Math.max(360, Math.min(560, Math.round(canvasWidth.value * 0.4))))
let canvas = null
let requestVersion = 0
let resizeHandler = null
// #ifdef H5
let viewportController = null
let decodedMapImage = null
let surfaceResizeObserver = null
// #endif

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
const MAP_BACKGROUND = '#e8eef5'
const ROUTE_COLOR = '#2f7ef7'
const NODE_COLOR = '#8b5cf6'
const zoneLabels = { charging: '充电区', receiving: '接收区', unloading: '卸货区', picking: '拣选区', public: '公共区' }
const legend = [
  { label: '路线', color: ROUTE_COLOR, shape: 'route-map-line-swatch' },
  { label: '节点', color: NODE_COLOR },
  { label: '车辆', color: ROUTE_COLOR, shape: 'route-map-vehicle-swatch' },
  ...Object.entries(ZONE_COLORS).map(([key, color]) => ({ label: zoneLabels[key], color, shape: 'route-map-zone-swatch' }))
]

watch(() => visualization.value.map_id, loadMap, { immediate: true })
watch(() => [props.status.route_visualization, map.value, mapImage.value], () => nextTick(redrawMap), { deep: true })
// #ifdef H5
watch(mapSurface, async (surfaceView) => {
  const surface = surfaceView?.$el
  surfaceResizeObserver?.disconnect()
  viewportController?.dispose()
  viewportController = null
  if (surface) {
    const measure = () => {
      if (mapSurface.value !== surfaceView) return
      const width = Math.max(1, Math.round(surface.getBoundingClientRect().width))
      if (canvasWidth.value !== width) canvasWidth.value = width
    }
    surfaceResizeObserver = new ResizeObserver(() => requestAnimationFrame(measure))
    surfaceResizeObserver.observe(surface)
    measure()
    await nextTick()
    if (mapSurface.value === surfaceView) viewportController = mountRouteMapViewport(surface, drawRouteMap)
  }
}, { flush: 'post' })
// #endif
onMounted(() => {
  // #ifndef H5
  canvas = uni.createCanvasContext('route-mini-map')
  resizeHandler = () => nextTick(measureCanvas)
  if (typeof window !== 'undefined') window.addEventListener('resize', resizeHandler)
  nextTick(measureCanvas)
  // #endif
})
onUnmounted(() => {
  requestVersion += 1
  // #ifdef H5
  surfaceResizeObserver?.disconnect()
  viewportController?.dispose()
  // #endif
  // #ifndef H5
  if (resizeHandler && typeof window !== 'undefined') window.removeEventListener('resize', resizeHandler)
  // #endif
})

async function loadMap(mapId) {
  requestVersion += 1
  const version = requestVersion
  map.value = null
  mapImage.value = ''
  if (!mapId || !props.vehicleId) return
  loading.value = true
  try {
    const [metadata, imageSource] = await Promise.all([
      fetchVehicleRouteMap(props.vehicleId, mapId),
      fetchVehicleRouteMapImage(props.vehicleId, mapId)
    ])
    if (version !== requestVersion || metadata.map_id !== mapId) return
    // #ifdef H5
    const image = await decodeMapImage(imageSource)
    if (version !== requestVersion) return
    decodedMapImage = colorOccupancyMap(image)
    // #endif
    map.value = metadata
    mapImage.value = imageSource
  } catch (error) {
    if (version === requestVersion) {
      console.error('路网地图加载失败', error)
      map.value = null
    }
  } finally {
    if (version === requestVersion) loading.value = false
  }
}

// #ifdef H5
function decodeMapImage(source) {
  return new Promise((resolve, reject) => {
    const image = new Image()
    image.onload = () => resolve(image)
    image.onerror = () => reject(new Error('地图图片解码失败'))
    image.src = source
  })
}

function colorOccupancyMap(image) {
  const raster = document.createElement('canvas')
  raster.width = image.naturalWidth
  raster.height = image.naturalHeight
  const context = raster.getContext('2d')
  context.drawImage(image, 0, 0)
  const pixels = context.getImageData(0, 0, raster.width, raster.height)
  const { data } = pixels
  // Match the console's default occupancy thresholds and render unknown cells transparently.
  for (let i = 0; i < data.length; i += 4) {
    const occupancy = 1 - data[i] / 255
    if (occupancy <= 0.65 && occupancy >= 0.196) {
      data[i + 3] = 0
    } else {
      const gray = occupancy > 0.65 ? 45 : 250
      data[i] = data[i + 1] = data[i + 2] = gray
    }
  }
  context.putImageData(pixels, 0, 0)
  return raster
}

function drawRouteMap({ canvas: context, viewport, camera }) {
  canvas = createCanvasAdapter(context)
  draw(viewport, camera)
}
// #endif

function redrawMap() {
  // #ifdef H5
  viewportController?.scheduleDraw()
  // #endif
  // #ifndef H5
  nextTick(measureCanvas)
  // #endif
}

// #ifdef H5
function changeZoom(factor) {
  viewportController?.zoom(factor)
}

function rotateMap(direction) {
  viewportController?.rotate(direction * Math.PI / 12)
}

function fitMap() {
  viewportController?.fit()
}

function createCanvasAdapter(context) {
  return Object.assign(context, {
    setFillStyle(color) { context.fillStyle = color },
    setStrokeStyle(color) { context.strokeStyle = color },
    setLineWidth(width) { context.lineWidth = width },
    setFontSize(size) { context.font = size + 'px sans-serif' }
  })
}
// #endif

function measureCanvas() {
  if (!hasMap.value) return
  uni.createSelectorQuery().select('#route-mini-map').boundingClientRect((rect) => {
    if (!rect?.width) return
    const width = Math.max(1, Math.round(rect.width))
    if (canvasWidth.value !== width) {
      canvasWidth.value = width
      nextTick(draw)
      return
    }
    draw()
  }).exec()
}

function draw(viewport, camera) {
  if (!canvas || !hasMap.value) return
  viewport = viewport || { width: canvasWidth.value, height: canvasHeight.value }
  const currentMap = map.value
  const projection = createMapProjection(currentMap, viewport, camera)
  const markerScale = Math.max(0.75, Math.min(1, viewport.width / 1100))
  const labelNodeIds = routeLabelNodeIds(currentMap)
  const labelPositions = []
  canvas.setFillStyle(MAP_BACKGROUND)
  canvas.fillRect(0, 0, viewport.width, viewport.height)
  drawImage(currentMap, viewport, projection)
  currentMap.zones.forEach((zone) => drawZone(zone, viewport, projection))
  currentMap.route_edges.forEach((edge) => drawEdge(edge, viewport, projection, markerScale, String(edge.id) === String(visualization.value.nearest_edge?.edge_id)))
  currentMap.route_nodes.forEach((node) => drawNode(node, viewport, projection, markerScale, labelNodeIds, labelPositions))
  drawVehicle(viewport, projection, markerScale)
  // #ifndef H5
  canvas.draw()
  // #endif
}

function drawImage(currentMap, viewport, projection) {
  if (!mapImage.value || typeof canvas.drawImage !== 'function') return
  // #ifdef H5
  if (!decodedMapImage) return
  canvas.save()
  canvas.imageSmoothingEnabled = false
  canvas.transform(...projectMapImage(currentMap, viewport, projection))
  canvas.drawImage(decodedMapImage, 0, 0)
  canvas.restore()
  return
  // #endif
  const origin = projectMapPoint(currentMap, mapImageTopLeft(currentMap), viewport, projection)
  canvas.save()
  canvas.translate(origin.x, origin.y)
  if (projection.rotateForLandscape) canvas.rotate(Math.PI / 2)
  canvas.scale(projection.scale, projection.scale)
  canvas.drawImage(mapImage.value, 0, 0, currentMap.width * currentMap.resolution, currentMap.height * currentMap.resolution)
  canvas.restore()
}

function drawZone(zone, viewport, projection) {
  const ring = zone.geometry.coordinates[0]
  canvas.beginPath()
  ring.forEach(([x, y], index) => {
    const point = projectMapPoint(map.value, [x, y], viewport, projection)
    if (index === 0) canvas.moveTo(point.x, point.y)
    else canvas.lineTo(point.x, point.y)
  })
  canvas.setFillStyle(toRgba(zoneColor(zone.properties.zone), zone.properties.opacity))
  canvas.fill()
}

function drawEdge(edge, viewport, projection, markerScale, highlighted) {
  canvas.beginPath()
  edge.points.forEach(([x, y], index) => {
    const point = projectMapPoint(map.value, [x, y], viewport, projection)
    if (index === 0) canvas.moveTo(point.x, point.y)
    else canvas.lineTo(point.x, point.y)
  })
  canvas.setStrokeStyle(highlighted ? '#f5a524' : ROUTE_COLOR)
  canvas.setLineWidth((highlighted ? 3.5 : 2.5) * markerScale)
  canvas.stroke()
}

function drawNode(node, viewport, projection, markerScale, labelNodeIds, labelPositions) {
  const point = projectMapPoint(map.value, [node.x, node.y], viewport, projection)
  canvas.beginPath()
  canvas.arc(point.x, point.y, 4.5 * markerScale, 0, Math.PI * 2)
  canvas.setFillStyle(NODE_COLOR)
  canvas.fill()
  canvas.setStrokeStyle('#fff')
  canvas.setLineWidth(1.5 * markerScale)
  canvas.stroke()
  const overlapsLabel = labelPositions.some((label) =>
    Math.hypot(label.x - point.x, label.y - point.y) < 52 * markerScale)
  if (node.name && labelNodeIds.has(String(node.id)) && !overlapsLabel) {
    labelPositions.push(point)
    canvas.setFillStyle(DEFAULT_ROUTE_COLOR)
    canvas.setFontSize(12 * markerScale)
    canvas.fillText(node.name, point.x + 7 * markerScale, point.y - 7 * markerScale)
  }
}

function drawVehicle(viewport, projection, markerScale) {
  const pose = visualization.value
  if (isExpired.value || !pose.pose_valid || !Number.isFinite(Number(pose.x))) return
  const point = projectMapPoint(map.value, [pose.x, pose.y], viewport, projection)
  const angle = projection.rotation + (projection.rotateForLandscape ? Math.PI / 2 : 0) + map.value.origin_yaw - Number(pose.yaw || 0)
  canvas.save()
  canvas.translate(point.x, point.y)
  canvas.rotate(angle)
  canvas.beginPath()
  canvas.moveTo(14 * markerScale, 0)
  canvas.lineTo(-8 * markerScale, 9 * markerScale)
  canvas.lineTo(-4 * markerScale, 0)
  canvas.lineTo(-8 * markerScale, -9 * markerScale)
  canvas.closePath()
  canvas.setFillStyle(ROUTE_COLOR)
  canvas.fill()
  canvas.setStrokeStyle('#fff')
  canvas.setLineWidth(2 * markerScale)
  canvas.stroke()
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
.route-map-canvas { width: 100%; background: #e8eef5; border-radius: 16rpx; }
.route-map-viewport { position: relative; width: 100%; overflow: hidden; border-radius: 16rpx; background: #e8eef5; }
.route-map-surface { position: absolute; inset: 0; overflow: hidden; touch-action: none; cursor: grab; }
.route-map-surface:active { cursor: grabbing; }
.route-map-controls { position: absolute; top: 12px; right: 12px; left: 12px; display: flex; flex-wrap: wrap; justify-content: flex-end; gap: 6px; pointer-events: none; }
.route-map-control, .route-map-fit { display: flex; align-items: center; justify-content: center; min-width: 40px; height: 40px; margin: 0; padding: 0 9px; border: 1px solid rgba(209, 217, 227, .9); border-radius: 10px; background: rgba(255, 255, 255, .94); color: #344054; font-size: 19px; line-height: 1; box-shadow: 0 4px 12px rgba(28, 42, 61, .08); pointer-events: auto; }
.route-map-control::after, .route-map-fit::after { border: 0; }
.route-map-fit { font-size: 13px; }
.route-map-empty { height: 260px; display: flex; align-items: center; justify-content: center; color: #6B7280; background: #F5F7FA; border-radius: 16rpx; font-size: 26rpx; }
.route-map-legend { display: flex; flex-wrap: wrap; gap: 16rpx; margin-top: 16rpx; color: #667085; font-size: 22rpx; }
.route-map-legend-item { display: flex; align-items: center; gap: 6rpx; }
.route-map-swatch { width: 18rpx; height: 18rpx; border-radius: 50%; }
.route-map-line-swatch { width: 22rpx; height: 5rpx; border-radius: 2rpx; }
.route-map-vehicle-swatch { border-radius: 0; clip-path: polygon(0 0, 100% 50%, 0 100%, 20% 50%); }
.route-map-zone-swatch { border-radius: 3rpx; }
.route-map-details { display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 16rpx; margin-top: 16rpx; color: #475467; font-size: 24rpx; }
.route-map-details text { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
@media (max-width: 640px) {
  .route-map-details { grid-template-columns: 1fr; gap: 8rpx; }
}
</style>
