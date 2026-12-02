<template>
  <view class="page">
    <view class="top-bar">
      <view>
        <text class="title">车辆管理</text>
        <text class="subtitle">{{ userText }}</text>
      </view>
    </view>

    <view class="stats-grid">
      <view class="stat-card">
        <text class="stat-value">{{ stats.total }}</text>
        <text class="stat-label">总车辆</text>
      </view>
      <view class="stat-card">
        <text class="stat-value">{{ stats.online }}</text>
        <text class="stat-label">在线</text>
      </view>
      <view class="stat-card">
        <text class="stat-value">{{ stats.warning + stats.error }}</text>
        <text class="stat-label">异常</text>
      </view>
      <view class="stat-card">
        <text class="stat-value">{{ batteryText(stats.averageBatteryPercent) }}</text>
        <text class="stat-label">平均电量</text>
      </view>
    </view>

    <view class="toolbar">
      <button class="toolbar-button" :loading="loading" @click="loadVehicles">刷新</button>
    </view>

    <view v-if="!admin" class="bind-card">
      <text class="bind-title">绑定车辆</text>
      <view class="bind-row">
        <input
          v-model="bindVehicleId"
          class="bind-input"
          placeholder="输入小车 ID"
          confirm-type="done"
          @confirm="handleBindVehicle"
        />
        <button class="bind-button" :loading="bindingVehicle" @click="handleBindVehicle">绑定</button>
      </view>
    </view>

    <view v-if="vehicles.length === 0" class="empty">暂无可查看车辆</view>

    <view
      v-for="vehicle in vehicles"
      :key="vehicle.id"
      class="vehicle-card"
      @click="openVehicle(vehicle)"
    >
      <view class="vehicle-head">
        <view>
          <text class="vehicle-name">{{ vehicle.name }}</text>
          <text class="vehicle-sn">{{ vehicle.sn }}</text>
          <text v-if="vehicle.userRemark" class="vehicle-remark">备注：{{ vehicle.userRemark }}</text>
        </view>
        <button
          v-if="!admin"
          class="remark-mini-button"
          @click.stop="openRemarkEditor(vehicle)"
        >
          备注
        </button>
      </view>

      <view class="status-strip">
        <view class="state-pill state-pill-strong" :class="faultClass(vehicle.overallLevel)">
          <text class="state-label">故障状态</text>
          <text class="state-value">{{ faultText(vehicle.overallLevel) }}</text>
        </view>
        <view class="state-pill state-pill-strong" :class="onlineClass(vehicle)">
          <text class="state-label">连接</text>
          <text class="state-value">{{ vehicle.online ? '在线' : '离线' }}</text>
        </view>
        <view class="state-pill state-pill-strong" :class="batteryClass(vehicle.batteryPercent)">
          <text class="state-label">电量</text>
          <text class="state-value">{{ batteryText(vehicle.batteryPercent) }}</text>
        </view>
        <view class="state-pill state-pill-strong" :class="billingClass(vehicle)">
          <text class="state-label">扣费</text>
          <text class="state-value">{{ billingStateText(vehicle) }}</text>
          <text class="state-extra">{{ billingText(vehicle) }}</text>
        </view>
      </view>

      <view class="vehicle-meta">
        <text v-if="vehicle.billingBlocked" class="overdue-text">欠费 ¥{{ moneyText(vehicle.overdueCents) }}</text>
        <text>更新 {{ formatTime(vehicle.updatedAt) }}</text>
      </view>

      <view class="billing-schedule">
        <view class="schedule-item">
          <text class="schedule-label">绑定时间</text>
          <text class="schedule-value">{{ formatTime(vehicle.bindingStartedAt) }}</text>
        </view>
        <view class="schedule-item">
          <text class="schedule-label">租赁截止</text>
          <text class="schedule-value">{{ leaseExpiresText(vehicle) }}</text>
        </view>
        <view class="schedule-item">
          <text class="schedule-label">下次扣费</text>
          <text class="schedule-value">{{ nextBillingText(vehicle) }}</text>
        </view>
      </view>

      <view v-if="vehicle.billingBlocked" class="billing-alert">
        {{ vehicle.billingMessage || '车辆欠费，已暂停使用' }}
      </view>
      <view v-if="vehicle.nextBillingInsufficient" class="billing-alert">
        余额不足，下次扣费需要 ¥{{ moneyText(vehicle.nextBillingAmountCents) }}，请及时充值
      </view>

      <view class="progress-block">
        <view class="progress-head">
          <text class="progress-title">{{ vehicle.workProgress?.text || '暂无工作进度' }}</text>
          <text class="progress-percent">{{ progressPercent(vehicle) }}%</text>
        </view>
        <view class="progress-track">
          <view class="progress-fill" :style="{ width: `${progressPercent(vehicle)}%` }"></view>
        </view>
        <text class="progress-stage">阶段：{{ vehicle.workProgress?.stage || '-' }}</text>
      </view>
    </view>
  </view>
</template>

<script setup>
import { computed, onMounted, onUnmounted, reactive, ref } from 'vue'
import { onHide, onShow } from '@dcloudio/uni-app'
import { bindVehicleById, fetchVehicles, updateMyVehicleRemark } from '../../services/vehicleApi'
import { connectStatusStream } from '../../services/statusApi'
import { getCurrentUser, isAdmin } from '../../stores/session'
import { formatPercent, getLevelMeta } from '../../utils/status'

const vehicles = ref([])
const stats = ref({
  total: 0,
  online: 0,
  offline: 0,
  warning: 0,
  error: 0,
  averageBatteryPercent: null
})
const loading = ref(false)
const bindingVehicle = ref(false)
const remarkVehicleId = ref('')
const bindVehicleId = ref('')
const remarkMap = reactive({})
const user = ref(getCurrentUser())
const remindedOverdue = ref(false)
const admin = computed(() => isAdmin(user.value))
const userText = computed(() => `${user.value?.displayName || user.value?.username || '-'} · ${admin.value ? '管理员' : '普通用户'}`)
const STATUS_TIMEOUT_MS = 30000
const streams = new Map()
const offlineTimers = new Map()
let hasLoaded = false
let permissionReloadTimer = null

onMounted(loadVehicles)

onShow(() => {
  user.value = getCurrentUser()
  if (hasLoaded) loadVehicles()
})

onHide(() => {
  closeStatusStreams()
})

onUnmounted(() => {
  closeStatusStreams()
  clearPermissionReloadTimer()
})

async function loadVehicles() {
  loading.value = true
  try {
    const data = await fetchVehicles()
    vehicles.value = data.items
    stats.value = data.stats
    resetRemarkMap(data.items)
    resetStatusStreams(data.items)
    remindOverdueVehicles(data.items)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    hasLoaded = true
    loading.value = false
  }
}

function resetStatusStreams(items) {
  closeStatusStreams()
  ;(items || []).forEach((vehicle) => {
    const stream = connectStatusStream(vehicle.id, {
      onMessage(data) {
        mergeVehicleStatus(vehicle.id, data)
      },
      onRevoked(data) {
        handleStatusRevoked(vehicle.id, data)
      }
    })
    streams.set(vehicle.id, stream)
    scheduleVehicleOffline(vehicle.id)
  })
}

function closeStatusStreams() {
  streams.forEach((stream) => {
    if (stream && typeof stream.close === 'function') stream.close()
  })
  streams.clear()
  offlineTimers.forEach((timer) => clearTimeout(timer))
  offlineTimers.clear()
}

function handleStatusRevoked(vehicleId, data = {}) {
  streams.delete(vehicleId)
  if (offlineTimers.has(vehicleId)) {
    clearTimeout(offlineTimers.get(vehicleId))
    offlineTimers.delete(vehicleId)
  }
  markVehicleOffline(vehicleId)
  schedulePermissionReload(data.message)
}

function schedulePermissionReload() {
  if (permissionReloadTimer) return
  uni.showToast({ title: '权限已变更，正在刷新', icon: 'none' })
  permissionReloadTimer = setTimeout(async () => {
    permissionReloadTimer = null
    await loadVehicles()
  }, 600)
}

function clearPermissionReloadTimer() {
  if (!permissionReloadTimer) return
  clearTimeout(permissionReloadTimer)
  permissionReloadTimer = null
}

function mergeVehicleStatus(vehicleId, status) {
  vehicles.value = vehicles.value.map((vehicle) => {
    if (vehicle.id !== vehicleId) return vehicle
    return {
      ...vehicle,
      online: Boolean(status.connected),
      overallLevel: status.overall?.level || vehicle.overallLevel || 'UNKNOWN',
      batteryPercent: status.battery?.percent ?? vehicle.batteryPercent,
      updatedAt: status.updatedAt || vehicle.updatedAt,
      ...mergeBillingState(vehicle, status),
      workProgress: normalizeWorkProgress(status.workProgress || vehicle.workProgress)
    }
  })
  stats.value = buildStats(vehicles.value)
  scheduleVehicleOffline(vehicleId)
}

function mergeBillingState(vehicle, status) {
  return {
    billingStatus: status.billingStatus ?? vehicle.billingStatus,
    billingBlocked: status.billingBlocked ?? vehicle.billingBlocked,
    billingReason: status.billingReason ?? vehicle.billingReason,
    billingMessage: status.billingMessage ?? vehicle.billingMessage,
    overdueCents: status.overdueCents ?? vehicle.overdueCents,
    overdueCount: status.overdueCount ?? vehicle.overdueCount,
    overdueItems: status.overdueItems ?? vehicle.overdueItems
  }
}

function scheduleVehicleOffline(vehicleId) {
  if (offlineTimers.has(vehicleId)) {
    clearTimeout(offlineTimers.get(vehicleId))
  }
  offlineTimers.set(vehicleId, setTimeout(() => {
    markVehicleOffline(vehicleId)
    offlineTimers.delete(vehicleId)
  }, STATUS_TIMEOUT_MS))
}

function markVehicleOffline(vehicleId) {
  vehicles.value = vehicles.value.map((vehicle) => {
    if (vehicle.id !== vehicleId || vehicle.billingBlocked) return vehicle
    return {
      ...vehicle,
      online: false,
      overallLevel: 'UNKNOWN',
      batteryPercent: null,
      workProgress: normalizeWorkProgress(vehicle.workProgress)
    }
  })
  stats.value = buildStats(vehicles.value)
}

function openVehicle(vehicle) {
  uni.navigateTo({ url: `/pages/vehicle-detail/index?vehicleId=${vehicle.id}&name=${encodeURIComponent(vehicle.name)}` })
}

async function handleBindVehicle() {
  const vehicleId = bindVehicleId.value.trim()
  if (!vehicleId) {
    uni.showToast({ title: '请输入小车 ID', icon: 'none' })
    return
  }

  bindingVehicle.value = true
  try {
    await bindVehicleById(vehicleId)
    bindVehicleId.value = ''
    uni.showToast({ title: '绑定成功', icon: 'success' })
    await loadVehicles()
  } catch (error) {
    uni.showToast({ title: error.message || '绑定失败', icon: 'none' })
  } finally {
    bindingVehicle.value = false
  }
}

function resetRemarkMap(items) {
  Object.keys(remarkMap).forEach((key) => {
    delete remarkMap[key]
  })
  ;(items || []).forEach((vehicle) => {
    remarkMap[vehicle.id] = vehicle.userRemark || ''
  })
}

function openRemarkEditor(vehicle) {
  remarkMap[vehicle.id] = vehicle.userRemark || ''
  uni.showModal({
    title: '编辑备注',
    editable: true,
    placeholderText: '给这辆车写个备注',
    content: remarkMap[vehicle.id],
    confirmText: '保存',
    success: async (result) => {
      if (!result.confirm) return
      await handleSaveRemark(vehicle, result.content || '')
    }
  })
}

async function handleSaveRemark(vehicle, remark) {
  remarkVehicleId.value = vehicle.id
  try {
    await updateMyVehicleRemark(vehicle.id, remark)
    uni.showToast({ title: '备注已保存', icon: 'success' })
    await loadVehicles()
  } catch (error) {
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    remarkVehicleId.value = ''
  }
}

function levelText(level) {
  return getLevelMeta(level).text
}

function levelClass(level) {
  return getLevelMeta(level).className
}

function faultText(level) {
  const normalized = String(level || '').toUpperCase()
  if (normalized === 'OK') return '正常'
  if (normalized === 'WARN') return '告警'
  if (normalized === 'ERROR') return '故障'
  return '未知'
}

function faultClass(level) {
  const normalized = String(level || '').toUpperCase()
  if (normalized === 'OK') return 'state-ok'
  if (normalized === 'WARN') return 'state-warn'
  if (normalized === 'ERROR') return 'state-error'
  return 'state-unknown'
}

function batteryText(value) {
  return typeof value === 'number' ? formatPercent(value) : '-'
}

function onlineClass(vehicle) {
  return vehicle.online ? 'state-ok' : 'state-error'
}

function batteryClass(value) {
  if (typeof value !== 'number' || Number.isNaN(value)) return 'state-unknown'
  if (value < 20) return 'state-error'
  if (value < 50) return 'state-warn'
  return 'state-ok'
}

function billingClass(vehicle) {
  if (vehicle.billingBlocked) return 'state-error'
  if (!Number(vehicle.billingAmountCents || 0)) return 'state-unknown'
  return 'state-ok'
}

function billingStateText(vehicle) {
  if (vehicle.billingBlocked) return '欠费暂停'
  if (!Number(vehicle.billingAmountCents || 0)) return '未配置'
  return '正常'
}

function progressPercent(vehicle) {
  const value = Number(vehicle.workProgress?.percent || 0)
  if (Number.isNaN(value)) return 0
  return Math.max(0, Math.min(100, Math.round(value)))
}

function normalizeWorkProgress(value) {
  const percent = Number(value?.percent || 0)
  return {
    percent: Math.max(0, Math.min(100, Number.isNaN(percent) ? 0 : percent)),
    stage: value?.stage || '-',
    text: value?.text || '暂无工作进度',
    updatedAt: value?.updatedAt || ''
  }
}

function buildStats(items) {
  const batteryValues = items
    .map((item) => item.batteryPercent)
    .filter((value) => typeof value === 'number' && !Number.isNaN(value))
  return {
    total: items.length,
    online: items.filter((item) => item.online).length,
    offline: items.filter((item) => !item.online).length,
    warning: items.filter((item) => item.overallLevel === 'WARN').length,
    error: items.filter((item) => item.overallLevel === 'ERROR').length,
    averageBatteryPercent: batteryValues.length
      ? Math.round((batteryValues.reduce((sum, value) => sum + value, 0) / batteryValues.length) * 10) / 10
      : null
  }
}

function billingText(vehicle) {
  const amount = (Number(vehicle.billingAmountCents || 0) / 100).toFixed(2)
  return `按天 ¥${amount}`
}

function nextBillingText(vehicle) {
  const time = formatTime(vehicle.nextBillingAt)
  if (time === '-') return '-'
  return `${time} ¥${moneyText(vehicle.nextBillingAmountCents)}`
}

function leaseExpiresText(vehicle) {
  return formatDate(vehicle.leaseExpiresAt) || '长期租赁'
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

function formatTime(value) {
  if (!value) return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`
}

function formatDate(value) {
  if (!value) return ''
  const text = String(value)
  const match = text.match(/^(\d{4})-(\d{2})-(\d{2})/)
  if (match) return `${match[1]}-${match[2]}-${match[3]}`
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`
}

function remindOverdueVehicles(items) {
  if (remindedOverdue.value) return
  const overdueItems = (items || []).filter((item) => item.billingBlocked)
  if (overdueItems.length === 0) return

  remindedOverdue.value = true
  const total = overdueItems.reduce((sum, item) => sum + Number(item.overdueCents || 0), 0)
  uni.showModal({
    title: '车辆欠费提醒',
    content: `有 ${overdueItems.length} 辆车欠费，合计 ¥${moneyText(total)}，已暂停使用。`,
    showCancel: false,
    confirmText: '知道了'
  })
}
</script>

<style>
page {
  background: #eef2f5;
}

.page {
  min-height: 100vh;
  padding: 28rpx;
  box-sizing: border-box;
  color: #18212b;
}

.top-bar,
.vehicle-head,
.toolbar,
.vehicle-meta,
.status-strip,
.progress-head,
.pill-stack {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 16rpx;
}

.title {
  display: block;
  font-size: 42rpx;
  font-weight: 800;
}

.subtitle,
.vehicle-sn,
.vehicle-meta,
.empty,
.progress-stage {
  color: #66717f;
  font-size: 24rpx;
}

.stats-grid {
  display: grid;
  grid-template-columns: repeat(2, 1fr);
  gap: 16rpx;
  margin: 24rpx 0;
}

.stat-card,
.vehicle-card,
.bind-card,
.empty {
  border: 1rpx solid #d9e1ea;
  border-radius: 16rpx;
  background: #ffffff;
}

.stat-card {
  padding: 20rpx;
}

.stat-value {
  display: block;
  font-size: 38rpx;
  font-weight: 800;
}

.stat-label {
  display: block;
  margin-top: 6rpx;
  color: #66717f;
  font-size: 24rpx;
}

.toolbar {
  margin-bottom: 18rpx;
}

.toolbar-button,
.mini-button {
  margin: 0;
  border-radius: 16rpx;
  background: #1f6feb;
  color: #ffffff;
  font-size: 26rpx;
}

.toolbar-button {
  flex: 1;
}

.vehicle-card,
.bind-card,
.empty {
  margin-bottom: 18rpx;
  padding: 22rpx;
}

.bind-title {
  display: block;
  margin-bottom: 14rpx;
  font-size: 28rpx;
  font-weight: 800;
}

.bind-row {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 156rpx;
  gap: 14rpx;
  align-items: center;
}

.bind-input {
  height: 76rpx;
  min-width: 0;
  padding: 0 18rpx;
  border: 1rpx solid #d6dee8;
  border-radius: 16rpx;
  background: #f7f9fb;
  font-size: 26rpx;
  box-sizing: border-box;
}

.bind-button {
  height: 76rpx;
  margin: 0;
  border-radius: 16rpx;
  background: #1f6feb;
  color: #ffffff;
  line-height: 76rpx;
  font-size: 26rpx;
}

.vehicle-name {
  display: block;
  font-size: 32rpx;
  font-weight: 800;
}

.vehicle-sn {
  display: block;
  margin-top: 6rpx;
}

.vehicle-remark {
  display: block;
  margin-top: 6rpx;
  color: #475569;
  font-size: 24rpx;
  word-break: break-all;
}

.remark-mini-button {
  width: 118rpx;
  height: 58rpx;
  margin: 0;
  flex-shrink: 0;
  border: 1rpx solid #cbd5e1;
  border-radius: 16rpx;
  background: #ffffff;
  color: #334155;
  line-height: 58rpx;
  font-size: 24rpx;
}

.vehicle-meta {
  justify-content: flex-start;
  flex-wrap: wrap;
  margin-top: 18rpx;
}

.status-strip {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  align-items: stretch;
  margin-top: 20rpx;
}

.state-pill {
  width: 100%;
  min-width: 0;
  min-height: 132rpx;
  padding: 14rpx 18rpx;
  border: 1rpx solid transparent;
  border-radius: 16rpx;
  box-sizing: border-box;
  display: flex;
  flex-direction: column;
  justify-content: center;
}

.state-pill-strong {
  min-width: 0;
}

.state-label,
.state-value,
.state-extra {
  display: block;
}

.state-label {
  margin-bottom: 4rpx;
  font-size: 22rpx;
  font-weight: 700;
  opacity: 0.82;
}

.state-value {
  font-size: 34rpx;
  font-weight: 900;
  line-height: 1.15;
}

.state-extra {
  margin-top: 6rpx;
  font-size: 22rpx;
  font-weight: 700;
  opacity: 0.82;
}

.overdue-text {
  color: #d92d20;
  font-weight: 800;
}

.billing-alert {
  margin-top: 16rpx;
  padding: 14rpx 16rpx;
  border-radius: 16rpx;
  background: #fef2f2;
  color: #b42318;
  font-size: 24rpx;
  font-weight: 700;
}

.billing-schedule {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 14rpx;
  margin-top: 16rpx;
}

.schedule-item {
  min-width: 0;
  padding: 14rpx 16rpx;
  border: 1rpx solid #d9e1ea;
  border-radius: 16rpx;
  background: #f7f9fb;
  box-sizing: border-box;
}

.schedule-label,
.schedule-value {
  display: block;
}

.schedule-label {
  color: #66717f;
  font-size: 22rpx;
  font-weight: 700;
}

.schedule-value {
  margin-top: 6rpx;
  color: #18212b;
  font-size: 24rpx;
  font-weight: 800;
  word-break: break-all;
}

.progress-block {
  margin-top: 20rpx;
}

.progress-title {
  flex: 1;
  color: #334155;
  font-size: 26rpx;
  font-weight: 700;
}

.progress-percent {
  color: #1f6feb;
  font-size: 24rpx;
  font-weight: 800;
}

.progress-track {
  height: 16rpx;
  margin: 12rpx 0 8rpx;
  overflow: hidden;
  border-radius: 16rpx;
  background: #dbe4ee;
}

.progress-fill {
  height: 100%;
  border-radius: 16rpx;
  background: #1f6feb;
}

.level-pill {
  min-width: 78rpx;
  padding: 8rpx 12rpx;
  border-radius: 16rpx;
  text-align: center;
  font-size: 22rpx;
  font-weight: 700;
}

.pill-stack {
  flex-shrink: 0;
  flex-direction: column;
  align-items: flex-end;
  gap: 8rpx;
}

.billing-pill {
  min-width: 118rpx;
  padding: 8rpx 12rpx;
  border-radius: 16rpx;
  background: #d92d20;
  color: #ffffff;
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

.state-ok {
  border-color: #bbf7d0;
  background: #ecfdf3;
  color: #167647;
}

.state-warn {
  border-color: #fedf89;
  background: #fffaeb;
  color: #b54708;
}

.state-error {
  border-color: #fecaca;
  background: #fef2f2;
  color: #b42318;
}

.state-unknown {
  border-color: #d9e1ea;
  background: #f7f9fb;
  color: #66717f;
}

@media screen and (max-width: 520px) {
  .status-strip {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }
}
</style>
