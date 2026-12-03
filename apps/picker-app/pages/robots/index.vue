<template>
  <UxShell :title="pageTitle" :show-back="showBack" :active-tab="shellActiveTab">
    <view class="ux-content robot-list-content">
      <view class="ux-card ux-between">
        <view>
          <text class="ux-eyebrow">后端小车数据</text>
          <text class="ux-card-title">{{ henhouseId ? (henhouseName || '当前鸡房') : '已授权小车' }}</text>
        </view>
        <view class="robot-total">
          <text>{{ vehicles.length }}</text>
          <text>台小车</text>
        </view>
      </view>

      <view v-if="henhouseId" class="scope-card">
        <text class="scope-label">当前只显示该鸡房下的小车</text>
        <text class="scope-value">{{ henhouseName || henhouseId }}</text>
      </view>

      <view class="ux-metric-grid ux-metric-grid-wide">
        <view class="ux-metric-card">
          <text class="ux-metric-value">{{ stats.total || 0 }}</text>
          <text class="ux-metric-label">总小车</text>
        </view>
        <view class="ux-metric-card">
          <text class="ux-metric-value">{{ stats.online || 0 }}</text>
          <text class="ux-metric-label">在线小车</text>
        </view>
        <view class="ux-metric-card">
          <text class="ux-metric-value">{{ abnormalCount }}</text>
          <text class="ux-metric-label">异常小车</text>
        </view>
        <view class="ux-metric-card">
          <text class="ux-metric-value">{{ averageBatteryText }}</text>
          <text class="ux-metric-label">平均电量</text>
        </view>
      </view>

      <view v-if="loading" class="empty-card">正在加载后端数据...</view>
      <view v-else-if="vehicles.length === 0" class="empty-card">暂无后端小车数据</view>

      <view class="ux-grid-responsive">
        <view
          v-for="item in vehicles"
          :key="item.id"
          class="robot-card"
          @click="goDetail(item)"
        >
          <image class="robot-image" :src="robotImage(item)" mode="aspectFill" />
          <view class="robot-main">
            <view class="robot-head">
              <view class="robot-title-block">
                <text class="robot-title">{{ item.name || item.sn || '未命名小车' }}</text>
                <text v-if="item.sn" class="robot-subtitle">SN：{{ item.sn }}</text>
              </view>
              <text class="status-badge" :class="statusClass(item)">
                <UxIcon :name="statusIcon(item)" :size="22" />
                <text>{{ statusText(item) }}</text>
              </text>
            </view>
            <VehicleId v-if="item.bindingCode" :vehicle-id="item.bindingCode" label="绑定码" />
            <view v-if="item.henhouseName || item.henhouseId" class="robot-house">
              {{ item.henhouseName || item.henhouseId }}
            </view>
            <view class="robot-meta">
              <view class="meta-item" :class="batteryClass(item.batteryPercent)">
                <UxIcon name="battery" :size="24" />
                <text>{{ batteryText(item.batteryPercent) }}</text>
              </view>
              <view class="meta-item eggs">
                <UxIcon name="egg" :size="24" />
                <text>{{ eggText(item) }}</text>
              </view>
            </view>
          </view>
          <view class="robot-side">
            <UxIcon class="robot-arrow" name="chevron-right" :size="34" />
          </view>
        </view>
      </view>

      <button v-if="henhouseId || features?.selfVehicleBinding" class="ux-action-button ux-content-action" @click="goAdd">
        <UxIcon name="plus" :size="30" />
        <text>{{ henhouseId ? '选择已有小车' : '绑定捡蛋小车' }}</text>
      </button>
    </view>
  </UxShell>
</template>

<script setup>
import { useCustomerFeatures } from '../../stores/features'
import { computed, ref } from 'vue'
import { onLoad, onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import VehicleId from '../../components/uxbox/VehicleId.vue'
import { getUxRobotImage, getUxRoute } from '../../data/uxbox'
import { getCurrentUser } from '../../stores/session'
import { fetchVehicles } from '../../services/vehicleApi'

const { features } = useCustomerFeatures()
const vehicles = ref([])
const loading = ref(false)
const henhouseId = ref('')
const henhouseName = ref('')
const stats = ref({
  total: 0,
  online: 0,
  offline: 0,
  warning: 0,
  error: 0,
  averageBatteryPercent: null
})
const adminMode = computed(() => getCurrentUser()?.role === 'admin')
const pageTitle = computed(() => henhouseId.value ? '鸡房小车列表' : '捡蛋小车列表')
const shellActiveTab = computed(() => adminMode.value && !henhouseId.value ? 'henhouse' : '')
const showBack = computed(() => !shellActiveTab.value)
const abnormalCount = computed(() => Number(stats.value.warning || 0) + Number(stats.value.error || 0))
const averageBatteryText = computed(() => batteryText(stats.value.averageBatteryPercent))

onLoad((options) => {
  henhouseId.value = options.henhouseId || ''
  henhouseName.value = decodeURIComponent(options.henhouseName || '')
})

onShow(() => {
  if (adminMode.value && !henhouseId.value) {
    uni.redirectTo({ url: getUxRoute('admin_vehicles') })
    return
  }
  loadVehicles()
})

async function loadVehicles() {
  loading.value = true
  try {
    const data = await fetchVehicles({ henhouseId: henhouseId.value })
    vehicles.value = data.items || []
    stats.value = data.stats || stats.value
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function goDetail(item) {
  const query = [
    `vehicleId=${encodeURIComponent(item.id)}`,
    `name=${encodeURIComponent(item.name || item.sn || '小车')}`
  ]
  if (item.henhouseId || henhouseId.value) query.push(`henhouseId=${encodeURIComponent(item.henhouseId || henhouseId.value)}`)
  if (item.henhouseName || henhouseName.value) query.push(`henhouseName=${encodeURIComponent(item.henhouseName || henhouseName.value)}`)
  uni.navigateTo({
    url: `${getUxRoute('picker_robot_details')}?${query.join('&')}`
  })
}

function goAdd() {
  if (!henhouseId.value) {
    uni.navigateTo({ url: getUxRoute('add_picker_robot') })
    return
  }
  uni.navigateTo({
    url: `${getUxRoute('add_picker_robot')}?henhouseId=${henhouseId.value}&henhouseName=${encodeURIComponent(henhouseName.value)}`
  })
}

function robotImage(item) {
  return getUxRobotImage(item)
}

function statusClass(item) {
  if (item.depositBlocked || item.billingBlocked || item.overallLevel === 'ERROR') return 'danger'
  if (item.overallLevel === 'WARN') return 'warn'
  return item.online ? 'ok' : 'unknown'
}

function statusText(item) {
  if (item.depositBlocked) return '未缴'
  if (item.billingBlocked) return '欠费'
  const level = String(item.overallLevel || '').toUpperCase()
  if (level === 'ERROR') return '故障'
  if (level === 'WARN') return '告警'
  if (item.online) return '工作中'
  return '离线'
}

function statusIcon(item) {
  if (item.depositBlocked || item.billingBlocked || item.overallLevel === 'ERROR') return 'alert'
  if (item.overallLevel === 'WARN') return 'alert'
  if (item.online) return 'activity'
  return 'info'
}

function batteryClass(value) {
  if (typeof value !== 'number') return 'unknown'
  if (value < 20) return 'danger'
  if (value < 50) return 'warn'
  return 'ok'
}

function batteryText(value) {
  return typeof value === 'number' ? `${value.toFixed(1)}%` : '-'
}

function eggText(item) {
  const value = item.collectedEggsToday ?? item.eggCount ?? item.pickupCount
  return typeof value === 'number' && !Number.isNaN(value) ? `${value} 个` : '- 个'
}
</script>

<style scoped>
.robot-total {
  text-align: right;
}

.robot-total text:first-child {
  display: block;
  color: #0f8f99;
  font-size: 46rpx;
  font-weight: 900;
}

.robot-total text:last-child {
  color: #697586;
  font-size: 22rpx;
}

.robot-card,
.empty-card {
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.robot-card {
  min-height: 176rpx;
  padding: 24rpx;
  display: flex;
  align-items: center;
  gap: 22rpx;
  box-sizing: border-box;
}

.empty-card {
  margin-bottom: 22rpx;
  padding: 24rpx;
  color: #697586;
  font-size: 26rpx;
}

.scope-card {
  margin-bottom: 22rpx;
  padding: 18rpx 20rpx;
  border: 1rpx solid #ccfbf1;
  border-radius: 16rpx;
  background: #f0fdfa;
}

.scope-label,
.scope-value {
  display: block;
}

.scope-label {
  color: #0f766e;
  font-size: 23rpx;
  font-weight: 700;
}

.scope-value {
  margin-top: 6rpx;
  color: #172033;
  font-size: 28rpx;
  font-weight: 900;
  word-break: break-all;
}

.robot-image {
  width: 124rpx;
  height: 124rpx;
  border-radius: 20rpx;
  display: block;
  overflow: hidden;
  background: #ecfeff;
  flex-shrink: 0;
}

.robot-main {
  flex: 1;
  min-width: 0;
}

.robot-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 14rpx;
}

.robot-title-block {
  flex: 1;
  min-width: 0;
}

.robot-title,
.robot-subtitle {
  display: block;
}

.robot-title {
  color: #111827;
  font-size: 31rpx;
  font-weight: 900;
  line-height: 1.2;
  word-break: break-all;
}

.robot-subtitle {
  overflow-wrap: anywhere;
  margin-top: 8rpx;
  color: #526174;
  font-size: 25rpx;
  line-height: 1.25;
}

.robot-house {
  margin-top: 8rpx;
  color: #64748b;
  font-size: 22rpx;
  line-height: 1.2;
  word-break: break-all;
}

.robot-meta {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 22rpx;
  margin-top: 22rpx;
  color: #5b6b82;
  font-size: 24rpx;
}

.meta-item {
  display: flex;
  align-items: center;
  gap: 6rpx;
  min-width: 0;
  color: #64748b;
  font-weight: 700;
}

.meta-item.ok {
  color: #16a34a;
}

.meta-item.warn {
  color: #ea580c;
}

.meta-item.danger {
  color: #dc2626;
}

.meta-item.unknown,
.meta-item.eggs {
  color: #64748b;
}

.status-badge {
  min-width: 116rpx;
  height: 46rpx;
  padding: 0 14rpx;
  border-radius: 999rpx;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6rpx;
  border: 1rpx solid transparent;
  font-size: 23rpx;
  font-weight: 900;
  white-space: nowrap;
  box-sizing: border-box;
}

.status-badge.ok {
  border-color: #bfdbfe;
  background: #dbeafe;
  color: #1d4ed8;
}

.status-badge.warn {
  border-color: #fde68a;
  background: #fef3c7;
  color: #a16207;
}

.status-badge.danger {
  border-color: #fecaca;
  background: #fee2e2;
  color: #b91c1c;
}

.status-badge.unknown {
  border-color: #e2e8f0;
  background: #f1f5f9;
  color: #64748b;
}

.robot-side {
  width: 34rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
}

.robot-arrow {
  color: #64748b;
}

@media (min-width: 768px) {
  .robot-list-content .robot-card {
    flex-direction: column;
    align-items: stretch;
  }

  .robot-list-content .robot-image {
    width: 100%;
    height: 144px;
  }

  .robot-list-content .robot-main {
    display: flex;
    flex-direction: column;
  }

  .robot-list-content .robot-meta {
    margin-top: auto;
    padding-top: 18rpx;
  }

  .robot-list-content .robot-side {
    display: none;
  }
}
</style>
