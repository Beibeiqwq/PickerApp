<template>
  <view v-if="vehicleId" class="vehicle-id">
    <text class="vehicle-id-value">{{ showLabel ? label + '：' : '' }}{{ vehicleId }}</text>
    <button class="vehicle-id-copy" :aria-label="'复制' + label" @click.stop="copyVehicleId">复制</button>
  </view>
</template>

<script setup>
const props = defineProps({
  vehicleId: { type: String, required: true },
  label: { type: String, default: '车辆 ID' },
  showLabel: { type: Boolean, default: true }
})

function copyVehicleId() {
  uni.setClipboardData({
    data: props.vehicleId,
    showToast: false,
    success: () => uni.showToast({ title: props.label + '已复制', icon: 'success' }),
    fail: () => uni.showToast({ title: '复制失败，请重试', icon: 'none' })
  })
}
</script>

<style scoped>
.vehicle-id {
  display: flex;
  align-items: center;
  gap: 10rpx;
  min-width: 0;
  margin-top: 4rpx;
  color: #526174;
  font-size: 22rpx;
  line-height: 1.4;
}

.vehicle-id-value {
  min-width: 0;
  word-break: break-all;
}

.vehicle-id-copy {
  flex-shrink: 0;
  margin: 0;
  padding: 0 12rpx;
  border-radius: 8rpx;
  background: #e8f7f6;
  color: #096a74;
  font-size: 22rpx;
  font-weight: 700;
  line-height: 48rpx;
}

.vehicle-id-copy::after {
  border: 0;
}
</style>
