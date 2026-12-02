<template>
  <UxShell title="鸡房详情" active-tab="henhouse" show-back>
    <view class="ux-content">
      <view v-if="loading" class="empty-card">正在加载后端数据...</view>
      <view v-else-if="!henhouse" class="empty-card">鸡房不存在</view>

      <template v-else>
        <view class="ux-split-layout">
          <view class="ux-split-panel">
            <view class="henhouse-card">
              <view class="hero-frame">
                <image class="hero-image" :src="henhouseImage" mode="aspectFill" />
              </view>

              <view class="henhouse-body">
                <text class="henhouse-title">{{ henhouse.name || '未命名鸡房' }}</text>
                <view class="detail-list">
                  <view class="detail-row">
                    <view class="detail-label">
                      <UxIcon name="pin" :size="28" />
                      <text>位置</text>
                    </view>
                    <text class="detail-value">{{ henhouse.location || '-' }}</text>
                  </view>
                  <view class="detail-row">
                    <view class="detail-label">
                      <UxIcon name="hash" :size="28" />
                      <text>鸡房 ID</text>
                    </view>
                    <text class="detail-value">{{ henhouse.id }}</text>
                  </view>
                  <view class="detail-row">
                    <view class="detail-label">
                      <UxIcon name="bot" :size="28" />
                      <text>配置小车数量</text>
                    </view>
                    <text class="detail-value">{{ robotCount }} 台</text>
                  </view>
                  <view class="detail-row remark-row">
                    <view class="detail-label">
                      <UxIcon name="note" :size="28" />
                      <text>备注</text>
                    </view>
                    <text class="detail-value">{{ henhouse.remark || '-' }}</text>
                  </view>
                </view>
              </view>
            </view>

            <view class="action-bar">
              <button class="action-button ghost" @click="goEdit">
                <UxIcon name="edit" :size="30" />
                <text>编辑鸡房</text>
              </button>
              <button class="action-button primary" @click="goAddRobot">
                <UxIcon name="plus" :size="30" />
                <text>添加小车</text>
              </button>
            </view>
          </view>
          <view class="ux-split-panel">
            <view class="ux-metric-grid ux-metric-grid-wide">
              <view class="ux-metric-card">
                <view class="metric-icon">
                  <UxIcon name="bot" :size="34" />
                </view>
                <text class="ux-metric-value">{{ stats.total || 0 }}</text>
                <text class="ux-metric-label">小车总数</text>
              </view>
              <view class="ux-metric-card">
                <view class="metric-icon">
                  <UxIcon name="activity" :size="34" />
                </view>
                <text class="ux-metric-value">{{ stats.online || 0 }}</text>
                <text class="ux-metric-label">在线小车</text>
              </view>
              <view class="ux-metric-card">
                <view class="metric-icon warn">
                  <UxIcon name="alert" :size="34" />
                </view>
                <text class="ux-metric-value">{{ abnormalCount }}</text>
                <text class="ux-metric-label">异常小车</text>
              </view>
              <view class="ux-metric-card">
                <view class="metric-icon">
                  <UxIcon name="battery" :size="34" />
                </view>
                <text class="ux-metric-value">{{ averageBatteryText }}</text>
                <text class="ux-metric-label">平均电量</text>
              </view>
            </view>

            <view class="section-head">
              <text class="ux-section-title">捡蛋小车列表</text>
            </view>

            <view v-if="vehicles.length === 0" class="empty-card">暂无归属当前鸡房的小车</view>

            <view v-else class="henhouse-vehicles">
              <view
                v-for="item in vehicles"
                :key="item.id"
                class="robot-card"
                @click="goRobotDetail(item)"
              >
                <image class="robot-avatar" :src="robotImage(item)" mode="aspectFill" />
                <view class="robot-main">
                  <view class="robot-top">
                    <view class="robot-title-block">
                      <text class="robot-title">{{ item.name || item.sn || '未命名小车' }}</text>
                      <text class="robot-subtitle">设备序列号：{{ item.sn || '-' }}</text>
                    </view>
                    <text class="status-badge" :class="statusClass(item)">{{ statusText(item) }}</text>
                  </view>
                  <VehicleId v-if="item.bindingCode" :vehicle-id="item.bindingCode" label="绑定码" />
                  <view class="robot-meta">
                    <view class="robot-meta-item">
                      <UxIcon name="battery" :size="24" />
                      <text :class="batteryClass(item.batteryPercent)">电量 {{ batteryText(item.batteryPercent) }}</text>
                    </view>
                    <view class="robot-meta-item">
                      <UxIcon name="activity" :size="24" />
                      <text>进度 {{ progressPercent(item) }}%</text>
                    </view>
                    <view class="robot-meta-item">
                      <UxIcon name="info" :size="24" />
                      <text>更新 {{ formatTime(item.updatedAt) }}</text>
                    </view>
                  </view>
                </view>
                <view class="robot-side">
                  <UxIcon class="robot-arrow" name="chevron-right" :size="34" />
                  <button
                    class="remove-button"
                    :disabled="removingVehicleId === item.id"
                    @click.stop="handleRemoveRobot(item)"
                  >
                    {{ removingVehicleId === item.id ? '移出中' : '移出' }}
                  </button>
                </view>
              </view>
            </view>
          </view>
        </view>
      </template>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, ref } from 'vue'
import { onLoad, onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import VehicleId from '../../components/uxbox/VehicleId.vue'
import { getUxRobotImage, getUxRoute, getUxWarehouseImage } from '../../data/uxbox'
import { fetchHenhouse, removeHenhouseVehicle } from '../../services/businessApi'

const id = ref('')
const loading = ref(false)
const removingVehicleId = ref('')
const henhouse = ref(null)
const vehicles = ref([])
const stats = ref({
  total: 0,
  online: 0,
  offline: 0,
  warning: 0,
  error: 0,
  averageBatteryPercent: null
})

const robotCount = computed(() => Number(henhouse.value?.robotCount ?? vehicles.value.length ?? 0))
const abnormalCount = computed(() => Number(stats.value.warning || 0) + Number(stats.value.error || 0))
const averageBatteryText = computed(() => batteryText(stats.value.averageBatteryPercent))
const henhouseImage = computed(() => getUxWarehouseImage(henhouse.value || {}))

onLoad((options) => {
  id.value = options.id || ''
})

onShow(loadDetail)

async function loadDetail() {
  if (!id.value) return
  loading.value = true
  try {
    const result = await fetchHenhouse(id.value)
    henhouse.value = result.data || null
    vehicles.value = result.vehicles || []
    stats.value = result.stats || stats.value
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function goEdit() {
  if (!id.value) return
  uni.navigateTo({ url: `${getUxRoute('edit_henhouse')}?id=${id.value}` })
}

function goAddRobot() {
  if (!id.value) return
  const name = encodeURIComponent(henhouse.value?.name || '')
  uni.navigateTo({ url: `${getUxRoute('add_picker_robot')}?henhouseId=${id.value}&henhouseName=${name}` })
}

function goRobotDetail(item) {
  const query = [
    `vehicleId=${encodeURIComponent(item.id)}`,
    `name=${encodeURIComponent(item.name || item.sn || '小车')}`,
    `henhouseId=${encodeURIComponent(henhouse.value?.id || item.henhouseId || '')}`,
    `henhouseName=${encodeURIComponent(henhouse.value?.name || '')}`
  ]
  uni.navigateTo({
    url: `${getUxRoute('picker_robot_details')}?${query.join('&')}`
  })
}

function robotImage(item) {
  return getUxRobotImage(item)
}

function handleRemoveRobot(item) {
  if (!id.value || !item?.id) return
  const name = item.name || item.sn || '小车'
  uni.showModal({
    title: '移出小车',
    content: `确定将 ${name} 从当前鸡房移出吗？小车仍保留在你的账号名下。`,
    confirmText: '移出',
    confirmColor: '#dc2626',
    success: async (res) => {
      if (!res.confirm) return
      removingVehicleId.value = item.id
      try {
        await removeHenhouseVehicle(id.value, item.id)
        uni.showToast({ title: '已移出鸡房', icon: 'success' })
        await loadDetail()
      } catch (error) {
        uni.showToast({ title: error.message || '移出失败', icon: 'none' })
      } finally {
        removingVehicleId.value = ''
      }
    }
  })
}

function statusText(item) {
  if (!item.online) return '离线'
  const level = String(item.overallLevel || '').toUpperCase()
  if (level === 'ERROR') return '故障'
  if (level === 'WARN') return '告警'
  if (level === 'OK') return '工作中'
  return '在线'
}

function statusClass(item) {
  const level = String(item.overallLevel || '').toUpperCase()
  if (level === 'ERROR') return 'danger'
  if (level === 'WARN') return 'warn'
  return item.online ? 'ok' : 'unknown'
}

function batteryClass(value) {
  if (typeof value !== 'number') return 'battery unknown'
  if (value < 20) return 'battery danger'
  if (value < 50) return 'battery warn'
  return 'battery ok'
}

function batteryText(value) {
  return typeof value === 'number' && !Number.isNaN(value) ? `${value.toFixed(1)}%` : '-'
}

function progressPercent(item) {
  const value = Number(item.workProgress?.percent || 0)
  if (Number.isNaN(value)) return 0
  return Math.max(0, Math.min(100, Math.round(value)))
}

function formatTime(value) {
  if (!value) return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}
</script>

<style scoped>
.henhouse-card,
.robot-card,
.empty-card {
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
}

.henhouse-card {
  margin-bottom: 22rpx;
  overflow: hidden;
}

.hero-frame {
  width: 100%;
  height: 384rpx;
  background: #eef2f7;
}

.hero-image,
.hero-placeholder {
  width: 100%;
  height: 100%;
}

.hero-placeholder {
  display: flex;
  align-items: center;
  justify-content: center;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
  font-size: 88rpx;
  font-weight: 900;
}

.henhouse-body {
  padding: 24rpx;
}

.henhouse-title {
  display: block;
  margin-bottom: 18rpx;
  color: #172033;
  font-size: 38rpx;
  font-weight: 900;
  line-height: 1.2;
}

.detail-list {
  border-top: 1rpx solid #edf1f5;
}

.detail-row {
  min-height: 76rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
  border-bottom: 1rpx solid #edf1f5;
}

.remark-row {
  align-items: flex-start;
  padding: 18rpx 0;
}

.detail-label {
  display: flex;
  align-items: center;
  gap: 10rpx;
  flex-shrink: 0;
  color: #697586;
  font-size: 25rpx;
}

.detail-value {
  min-width: 0;
  color: #172033;
  font-size: 26rpx;
  font-weight: 800;
  text-align: right;
  word-break: break-all;
}

.section-head {
  margin: 4rpx 0 14rpx;
}

.metric-icon {
  width: 56rpx;
  height: 56rpx;
  margin-bottom: 12rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #ecfeff;
  color: #0f8f99;
}

.metric-icon.warn {
  background: #fef3c7;
  color: #a16207;
}

.henhouse-vehicles {
  display: grid;
  gap: 16rpx;
}

.robot-card {
  min-height: 148rpx;
  padding: 20rpx;
  display: flex;
  align-items: center;
  gap: 18rpx;
}

.robot-avatar {
  width: 128rpx;
  height: 128rpx;
  border-radius: 16rpx;
  display: block;
  overflow: hidden;
  flex-shrink: 0;
  background: #ecfeff;
  color: #0f8f99;
  font-size: 44rpx;
  font-weight: 900;
}

.robot-main {
  flex: 1;
  min-width: 0;
}

.robot-top {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12rpx;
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
  color: #172033;
  font-size: 28rpx;
  font-weight: 900;
  line-height: 1.25;
  word-break: break-all;
}

.robot-subtitle,
.robot-meta,
.empty-card {
  color: #697586;
  font-size: 23rpx;
}

.robot-subtitle {
  margin-top: 8rpx;
  word-break: break-all;
}

.robot-meta {
  display: flex;
  flex-wrap: wrap;
  gap: 10rpx 20rpx;
  margin-top: 18rpx;
}

.robot-meta-item {
  display: flex;
  align-items: center;
  gap: 6rpx;
}

.status-badge {
  flex-shrink: 0;
  padding: 8rpx 14rpx;
  border: 1rpx solid transparent;
  border-radius: 999rpx;
  font-size: 22rpx;
  font-weight: 800;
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

.battery.ok {
  color: #16a34a;
}

.battery.warn {
  color: #ea580c;
}

.battery.danger {
  color: #dc2626;
}

.battery.unknown {
  color: #64748b;
}

.robot-arrow {
  flex-shrink: 0;
  color: #98a2b3;
}

.robot-side {
  width: 88rpx;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 14rpx;
  flex-shrink: 0;
}

.remove-button {
  width: 84rpx;
  min-height: 48rpx;
  margin: 0;
  padding: 0;
  border: 1rpx solid #fecaca;
  border-radius: 16rpx;
  background: #fff5f5;
  color: #dc2626;
  font-size: 22rpx;
  font-weight: 900;
  line-height: 48rpx;
}

.remove-button[disabled] {
  border-color: #e2e8f0;
  background: #f8fafc;
  color: #94a3b8;
}

.empty-card {
  padding: 28rpx;
}

.action-bar {
  margin-bottom: 22rpx;
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18rpx;
  padding-top: 22rpx;
  border-top: 1rpx solid #e6ebf2;
}

.action-button {
  min-width: 0;
  min-height: 88rpx;
  margin: 0;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10rpx;
  font-size: 28rpx;
  font-weight: 900;
}

.action-button.primary {
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
}

.action-button.ghost {
  border: 1rpx solid #d7dee8;
  background: #ffffff;
  color: #172033;
}

@media (max-width: 420px) {
  .robot-card {
    flex-wrap: wrap;
  }

  .robot-side {
    width: 100%;
    flex-direction: row-reverse;
    justify-content: space-between;
    padding-top: 12rpx;
    border-top: 1rpx solid #edf1f5;
  }
}
</style>
