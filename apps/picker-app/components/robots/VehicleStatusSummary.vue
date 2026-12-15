<template>
  <view>
    <view class="status-list">
      <view v-for="item in metricCards" :key="item.label" class="status-card">
        <view class="metric-left">
          <view class="metric-icon">
            <UxIcon :name="item.icon" :size="34" />
          </view>
          <view>
            <text class="metric-label">{{ item.label }}</text>
            <view class="metric-value-row">
              <text class="metric-value">{{ item.value }}</text>
              <text v-if="item.unit" class="metric-unit">{{ item.unit }}</text>
            </view>
          </view>
        </view>
      </view>
      <text class="status-update">最后更新：{{ status.updatedAt || formatTime(vehicle.updatedAt) }}</text>
    </view>

    <view class="ux-card">
      <text class="ux-section-title">小车状态</text>
      <view class="ux-info-row">
        <text class="ux-info-label">外设</text>
        <text class="ux-info-value">{{ status.devices.length ? status.devices.length + ' 项' : '暂无数据' }}</text>
      </view>
      <view class="ux-info-row">
        <text class="ux-info-label">机械臂</text>
        <text class="ux-info-value">{{ status.arm.level === 'UNKNOWN' ? '暂无数据' : getVehicleLevelText(status.arm.level) }}</text>
      </view>
      <view class="ux-info-row">
        <text class="ux-info-label">导航</text>
        <text class="ux-info-value">{{ status.route.state === 'UNKNOWN' ? '暂无数据' : status.route.state }}</text>
      </view>
    </view>
  </view>
</template>

<script setup>
import { computed } from 'vue'
import UxIcon from '../uxbox/UxIcon.vue'
import { formatTime } from '../../utils/format'
import { getVehicleLevelText } from '../../utils/status'

const props = defineProps({
  status: { type: Object, required: true },
  vehicle: { type: Object, required: true }
})

const pickupCount = computed(() => props.status.collectedEggsToday ?? props.status.eggCount ?? props.status.pickupCount ??
  props.vehicle.collectedEggsToday ?? props.vehicle.eggCount ?? props.vehicle.pickupCount ?? '-')
const batteryText = computed(() => {
  const value = props.status.battery?.percent ?? props.vehicle.batteryPercent
  return typeof value === 'number' ? `${value.toFixed(1)}` : '-'
})
const weightAvailable = computed(() => props.status.weightValid === true && typeof props.status.totalWeightKg === 'number')
const totalWeightText = computed(() => {
  if (props.status.weightOverload) return '超载'
  if (!weightAvailable.value) return '暂无数据'
  return props.status.totalWeightKg.toFixed(2)
})
const loadRateText = computed(() => {
  if (props.status.weightOverload) return '超载'
  if (!weightAvailable.value || typeof props.status.loadRatePercent !== 'number') return '暂无数据'
  return props.status.loadRatePercent.toFixed(1)
})
const metricCards = computed(() => [
  { label: '电池电量', value: batteryText.value, unit: batteryText.value === '-' ? '' : '%', icon: 'zap' },
  { label: '取货数量', value: pickupCount.value, unit: '', icon: 'egg' },
  { label: '总重量', value: totalWeightText.value, unit: weightAvailable.value ? 'kg' : '', icon: 'weight' },
  { label: '负载率', value: loadRateText.value, unit: weightAvailable.value && typeof props.status.loadRatePercent === 'number' ? '%' : '', icon: 'package' }
])
</script>

<style scoped>
.status-list {
  display: flex;
  flex-direction: column;
  gap: 18rpx;
  margin-bottom: 22rpx;
}

.status-card {
  padding: 24rpx;
  width: 100%;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-sizing: border-box;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.metric-left {
  display: flex;
  align-items: center;
  gap: 20rpx;
  min-width: 0;
}

.metric-icon {
  width: 64rpx;
  height: 64rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #ecfeff;
  color: #0f8f99;
  flex-shrink: 0;
}

.metric-label {
  display: block;
  color: #697586;
  font-size: 24rpx;
}

.metric-value-row {
  display: flex;
  align-items: baseline;
  gap: 6rpx;
  margin-top: 6rpx;
}

.metric-value {
  color: #16a34a;
  font-size: 42rpx;
  font-weight: 900;
  line-height: 1.1;
}

.metric-unit {
  color: #697586;
  font-size: 23rpx;
}

.status-update {
  color: #697586;
  font-size: 22rpx;
  text-align: center;
}
</style>
