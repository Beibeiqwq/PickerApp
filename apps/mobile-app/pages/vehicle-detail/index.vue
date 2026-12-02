<template>
  <view class="page">
    <view class="top-bar">
      <view>
        <text class="page-title">{{ vehicleName }}</text>
        <text class="page-subtitle">车辆实时状态</text>
      </view>
      <view class="connection" :class="connectionClass">
        <text class="dot"></text>
        <text>{{ connectedText }}</text>
      </view>
    </view>

    <view v-if="status.billingBlocked" class="billing-alert">
      <view class="billing-alert-head">
        <text class="billing-alert-title">{{ status.billingReason || '欠费暂停' }}</text>
        <text class="billing-alert-amount">¥{{ moneyText(status.overdueCents) }}</text>
      </view>
      <text class="billing-alert-text">{{ status.billingMessage || '车辆欠费，已暂停使用' }}</text>
      <text v-if="overdueSourceText" class="billing-alert-text">来源：{{ overdueSourceText }}</text>
    </view>

    <view class="overview">
      <view class="overall-card" :class="levelClass(status.overall.level)">
        <text class="overall-label">总体状态</text>
        <text class="overall-value">{{ status.overall.text }}</text>
        <text class="overall-time">更新时间 {{ status.updatedAt }}</text>
      </view>
      <view class="battery-card">
        <view class="battery-head">
          <text class="section-title">电池</text>
          <text class="level-pill" :class="levelClass(status.battery.level)">
            {{ levelText(status.battery.level) }}
          </text>
        </view>
        <text class="battery-percent">{{ formatPercent(status.battery.percent) }}</text>
        <view class="battery-track">
          <view class="battery-fill" :style="{ width: batteryWidth }"></view>
        </view>
      </view>
    </view>

    <view class="panel">
      <view class="panel-head">
        <text class="section-title">异常摘要</text>
      </view>
      <view class="summary-list">
        <text v-for="item in problemSummary" :key="item" class="summary-item">{{ item }}</text>
      </view>
    </view>

    <view class="panel">
      <view class="panel-head">
        <text class="section-title">外设状态</text>
      </view>
      <view class="device-list">
        <view v-for="device in status.devices" :key="device.name" class="device-row">
          <view class="device-main">
            <text class="device-name">{{ formatStatusName(device.name) }}</text>
            <text class="level-pill" :class="levelClass(device.level)">
              {{ levelText(device.level) }}
            </text>
          </view>
          <view class="metrics">
            <text>最近 {{ formatSeconds(device.timeSinceLastMsgSec) }}</text>
            <text>丢包 {{ formatLossRate(device.lossRate) }}</text>
            <text>消息 {{ device.totalMsgs }}</text>
          </view>
        </view>
      </view>
    </view>

    <view class="panel">
      <view class="panel-head">
        <text class="section-title">机械臂状态</text>
        <text class="level-pill" :class="levelClass(status.arm.level)">
          {{ levelText(status.arm.level) }}
        </text>
      </view>
      <view class="arm-summary">
        <view>
          <text class="meta-label">故障设备</text>
          <text class="meta-value">{{ formatStatusNames(status.arm.armName) }}</text>
        </view>
        <view>
          <text class="meta-label">故障位</text>
          <text class="meta-value">{{ formatFaultBits(status.arm.faultBits) }}</text>
        </view>
      </view>
      <view class="arm-list">
        <view v-for="item in status.arm.details" :key="item.name" class="arm-row">
          <view>
            <text class="device-name">{{ formatStatusName(item.name) }}</text>
            <text class="arm-message">{{ formatStatusMessage(item.message) }}</text>
          </view>
          <view class="arm-side">
            <text class="level-pill" :class="levelClass(item.level)">
              {{ levelText(item.level) }}
            </text>
            <text class="bits">{{ formatFaultBits(item.faultBits) }}</text>
          </view>
        </view>
      </view>
    </view>

    <view class="panel">
      <view class="panel-head">
        <text class="section-title">导航状态</text>
        <text class="level-pill" :class="status.route.actionServerAvailable ? 'level-ok' : 'level-unknown'">
          {{ routeAvailableText }}
        </text>
      </view>
      <view class="route-grid">
        <view class="route-item">
          <text class="meta-label">状态</text>
          <text class="meta-value">{{ status.route.state }}</text>
        </view>
        <view class="route-item">
          <text class="meta-label">阶段</text>
          <text class="meta-value">{{ status.route.stage }}</text>
        </view>
        <view class="route-item">
          <text class="meta-label">节点</text>
          <text class="meta-value">{{ routeNodeText }}</text>
        </view>
        <view class="route-item">
          <text class="meta-label">边</text>
          <text class="meta-value">{{ status.route.currentEdgeId }}</text>
        </view>
      </view>
      <text class="route-message">{{ status.route.message }}</text>
    </view>
  </view>
</template>

<script setup>
import { computed, onUnmounted, ref } from 'vue'
import { onHide, onLoad, onShow } from '@dcloudio/uni-app'
import { connectStatusStream, createEmptyStatus, getStatusSnapshot } from '../../services/statusApi'
import {
  buildProblemSummary,
  formatFaultBits,
  formatLossRate,
  formatPercent,
  formatSeconds,
  formatStatusMessage,
  formatStatusName,
  formatStatusNames,
  getLevelMeta
} from '../../utils/status'

const status = ref(createEmptyStatus())
const streamConnected = ref(false)
const vehicleId = ref('')
const vehicleName = ref('车辆详情')
const STATUS_TIMEOUT_MS = 30000
const BILLING_REFRESH_MS = 5000
let stream = null
let offlineTimer = null
let billingRefreshTimer = null

const batteryWidth = computed(() => {
  const percent = Math.max(0, Math.min(100, status.value.battery.percent || 0))
  return `${percent}%`
})

const connectedText = computed(() => {
  if (status.value.billingBlocked) return '欠费暂停'
  if (!status.value.connected) return status.value.updatedAt === '-' ? '等待连接' : '车辆离线'
  return streamConnected.value ? '实时连接' : '等待连接'
})
const connectionClass = computed(() => {
  if (status.value.billingBlocked) return 'blocked'
  return status.value.connected && streamConnected.value ? 'connected' : 'disconnected'
})
const problemSummary = computed(() => buildProblemSummary(status.value))
const overdueSourceText = computed(() => {
  const items = status.value.overdueItems || []
  if (items.length === 0) return ''
  const sources = items.slice(0, 2).map((item) => item.text || `${item.vehicleName || '车辆'} ${item.periodLabel || ''}`)
  return items.length > 2 ? `${sources.join('；')} 等 ${items.length} 笔` : sources.join('；')
})

onLoad((options) => {
  vehicleId.value = options.vehicleId || ''
  vehicleName.value = options.name ? decodeURIComponent(options.name) : '车辆详情'
  loadSnapshot()
})

onShow(() => {
  if (vehicleId.value) loadSnapshot()
})

onHide(() => {
  stopBillingRefreshTimer()
})

async function loadSnapshot() {
  if (!vehicleId.value) return
  try {
    const nextStatus = await getStatusSnapshot(vehicleId.value)
    status.value = nextStatus
    scheduleOfflineTimer()
    if (nextStatus.billingBlocked) {
      startBillingRefreshTimer()
    } else {
      stopBillingRefreshTimer()
    }
    connectStream()
  } catch (error) {
    uni.showToast({ title: error.message || '状态加载失败', icon: 'none' })
  }
}

function connectStream() {
  if (!vehicleId.value || stream) return
  stream = connectStatusStream(vehicleId.value, {
    onOpen() {
      streamConnected.value = true
    },
    onMessage(data) {
      status.value = data
      scheduleOfflineTimer()
      if (data.billingBlocked) {
        startBillingRefreshTimer()
      } else {
        stopBillingRefreshTimer()
      }
    },
    onClose() {
      streamConnected.value = false
    },
    onError() {
      streamConnected.value = false
    },
    onRevoked(data) {
      handleStreamRevoked(data)
    }
  })
}

function closeStream() {
  if (stream && typeof stream.close === 'function') {
    stream.close()
  }
  stream = null
  streamConnected.value = false
}

function startBillingRefreshTimer() {
  if (billingRefreshTimer) return
  billingRefreshTimer = setInterval(loadSnapshot, BILLING_REFRESH_MS)
}

function stopBillingRefreshTimer() {
  if (!billingRefreshTimer) return
  clearInterval(billingRefreshTimer)
  billingRefreshTimer = null
}

function scheduleOfflineTimer() {
  clearOfflineTimer()
  if (!status.value.connected || status.value.billingBlocked) return
  offlineTimer = setTimeout(markVehicleOffline, STATUS_TIMEOUT_MS)
}

function clearOfflineTimer() {
  if (!offlineTimer) return
  clearTimeout(offlineTimer)
  offlineTimer = null
}

function markVehicleOffline() {
  if (!status.value.connected || status.value.billingBlocked) return
  const previous = status.value
  status.value = {
    ...createEmptyStatus(),
    vehicleId: previous.vehicleId || vehicleId.value,
    updatedAt: previous.updatedAt,
    overall: { level: 'UNKNOWN', text: '车辆离线' },
    billingStatus: previous.billingStatus,
    billingBlocked: previous.billingBlocked,
    billingReason: previous.billingReason,
    billingMessage: previous.billingMessage,
    overdueCents: previous.overdueCents,
    overdueCount: previous.overdueCount,
    overdueItems: previous.overdueItems || []
  }
}

function handleStreamRevoked(data = {}) {
  stream = null
  streamConnected.value = false
  clearOfflineTimer()
  status.value = {
    ...createEmptyStatus(),
    vehicleId: vehicleId.value,
    updatedAt: status.value.updatedAt,
    overall: { level: 'UNKNOWN', text: '权限已变更' }
  }
  uni.showModal({
    title: '实时状态已断开',
    content: data.message || '账号或车辆权限已变更，请返回车辆列表刷新。',
    showCancel: false,
    confirmText: '知道了'
  })
}

function levelText(level) {
  return getLevelMeta(level).text
}

function levelClass(level) {
  return getLevelMeta(level).className
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

const routeAvailableText = computed(() => (status.value.route.actionServerAvailable ? '可用' : '不可用'))
const routeNodeText = computed(() => `${status.value.route.lastNodeId} -> ${status.value.route.nextNodeId}`)

onUnmounted(() => {
  clearOfflineTimer()
  stopBillingRefreshTimer()
  closeStream()
})
</script>

<style>
page {
  background: #eef2f5;
}

.page {
  min-height: 100vh;
  padding: 28rpx;
  color: #18212b;
  box-sizing: border-box;
}

.top-bar {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 20rpx;
  margin-bottom: 24rpx;
}

.page-title {
  display: block;
  font-size: 42rpx;
  font-weight: 700;
  line-height: 1.25;
}

.page-subtitle {
  display: block;
  margin-top: 6rpx;
  font-size: 24rpx;
  color: #66717f;
}

.connection {
  display: flex;
  align-items: center;
  flex-shrink: 0;
  gap: 8rpx;
  height: 52rpx;
  padding: 0 18rpx;
  border-radius: 16rpx;
  background: #dfe6ee;
  color: #5b6673;
  font-size: 24rpx;
}

.connection.connected {
  background: #dcefe6;
  color: #19724c;
}

.connection.blocked {
  background: #fef2f2;
  color: #b42318;
}

.dot {
  width: 12rpx;
  height: 12rpx;
  border-radius: 50%;
  background: currentColor;
}

.billing-alert {
  margin-bottom: 18rpx;
  padding: 20rpx;
  border: 1rpx solid #fecaca;
  border-radius: 16rpx;
  background: #fef2f2;
}

.billing-alert-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 16rpx;
  margin-bottom: 10rpx;
}

.billing-alert-title,
.billing-alert-amount {
  color: #b42318;
  font-size: 28rpx;
  font-weight: 800;
}

.billing-alert-text {
  display: block;
  margin-top: 6rpx;
  color: #7f1d1d;
  font-size: 24rpx;
  line-height: 1.5;
}

.overview {
  display: flex;
  gap: 18rpx;
  margin-bottom: 18rpx;
}

.overall-card,
.battery-card,
.panel {
  border: 1rpx solid #d9e1ea;
  border-radius: 16rpx;
  background: #ffffff;
  box-sizing: border-box;
}

.overall-card {
  flex: 1.25;
  min-height: 188rpx;
  padding: 24rpx;
  color: #ffffff;
}

.overall-label,
.overall-time {
  display: block;
  font-size: 24rpx;
  opacity: 0.9;
}

.overall-value {
  display: block;
  margin: 18rpx 0;
  font-size: 48rpx;
  font-weight: 800;
  line-height: 1.15;
}

.battery-card {
  flex: 0.75;
  min-height: 188rpx;
  padding: 22rpx;
}

.battery-head,
.panel-head,
.device-main,
.arm-row,
.arm-summary {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
}

.section-title {
  font-size: 30rpx;
  font-weight: 700;
}

.battery-percent {
  display: block;
  margin-top: 20rpx;
  font-size: 46rpx;
  font-weight: 800;
}

.battery-track {
  height: 16rpx;
  margin-top: 16rpx;
  overflow: hidden;
  border-radius: 16rpx;
  background: #dfe6ee;
}

.battery-fill {
  height: 100%;
  border-radius: 16rpx;
  background: #1f8a5b;
}

.panel {
  margin-bottom: 18rpx;
  padding: 22rpx;
}

.panel-head {
  margin-bottom: 18rpx;
}

.summary-list {
  display: flex;
  flex-wrap: wrap;
  gap: 12rpx;
}

.summary-item {
  padding: 10rpx 14rpx;
  border-radius: 16rpx;
  background: #f0f4f8;
  color: #425062;
  font-size: 24rpx;
}

.device-list,
.arm-list {
  display: flex;
  flex-direction: column;
  gap: 14rpx;
}

.device-row,
.arm-row {
  padding: 18rpx;
  border-radius: 16rpx;
  background: #f7f9fb;
}

.device-name {
  display: block;
  font-size: 28rpx;
  font-weight: 700;
}

.metrics {
  display: flex;
  flex-wrap: wrap;
  gap: 10rpx;
  margin-top: 14rpx;
  color: #637184;
  font-size: 22rpx;
}

.metrics text {
  flex: 1;
  min-width: 150rpx;
}

.level-pill {
  min-width: 78rpx;
  padding: 8rpx 12rpx;
  border-radius: 16rpx;
  text-align: center;
  font-size: 22rpx;
  font-weight: 700;
}

.level-ok {
  background: #1f8a5b;
  color: #ffffff;
}

.level-warn {
  background: #f3b33d;
  color: #1f2328;
}

.level-error {
  background: #c83e36;
  color: #ffffff;
}

.level-unknown {
  background: #7a8592;
  color: #ffffff;
}

.arm-summary {
  align-items: stretch;
  margin-bottom: 16rpx;
}

.arm-summary > view,
.route-item {
  flex: 1;
  padding: 16rpx;
  border-radius: 16rpx;
  background: #f7f9fb;
}

.meta-label,
.arm-message,
.route-message {
  display: block;
  color: #6b7787;
  font-size: 22rpx;
}

.meta-value {
  display: block;
  margin-top: 8rpx;
  font-size: 28rpx;
  font-weight: 700;
  color: #1d2733;
}

.arm-message {
  margin-top: 6rpx;
}

.arm-side {
  display: flex;
  flex-direction: column;
  align-items: flex-end;
  gap: 8rpx;
}

.bits {
  color: #657284;
  font-size: 22rpx;
}

.route-grid {
  display: flex;
  flex-wrap: wrap;
  gap: 14rpx;
}

.route-item {
  min-width: 260rpx;
}

.route-message {
  margin-top: 16rpx;
}

.overall-card.level-ok {
  background: #1f8a5b;
}

.overall-card.level-warn {
  background: #f3b33d;
  color: #1f2328;
}

.overall-card.level-error {
  background: #c83e36;
}

.overall-card.level-unknown {
  background: #7a8592;
}

@media screen and (max-width: 420px) {
  .overview {
    flex-direction: column;
  }
}
</style>
