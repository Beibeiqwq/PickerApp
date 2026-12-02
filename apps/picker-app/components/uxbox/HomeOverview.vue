<template>
  <view>
    <view class="overview-header">
      <text class="ux-section-title">{{ title }}</text>
      <button class="overview-refresh" :disabled="loading" :loading="loading" @click="$emit('refresh')">刷新</button>
    </view>

    <view class="overview-grid">
      <button v-for="card in cards" :key="card.label" class="overview-card" @click="$emit('navigate', card.pageId)">
        <view class="overview-label">
          <UxIcon :name="card.icon" :size="30" />
          <text>{{ card.label }}</text>
        </view>
        <text class="overview-value">{{ card.value ?? '—' }}</text>
        <view v-if="card.showOnline && vehicleStats" class="overview-vehicle">
          <view class="overview-track" aria-hidden="true">
            <view class="overview-online" :style="{ width: onlinePercent + '%' }"></view>
          </view>
          <view class="overview-legend">
            <text class="overview-online-text">在线 {{ vehicleStats.online }}</text>
            <text>离线 {{ vehicleStats.offline }}</text>
            <text>在线率 {{ onlinePercent }}%</text>
          </view>
        </view>
      </button>
    </view>
    <text v-if="failed && !loading" class="overview-error">部分统计加载失败，请刷新重试。</text>
  </view>
</template>

<script setup>
import { computed } from 'vue'
import UxIcon from './UxIcon.vue'

const props = defineProps({
  title: { type: String, required: true },
  cards: { type: Array, required: true },
  vehicleStats: { type: Object, default: null },
  loading: Boolean,
  failed: Boolean
})
defineEmits(['navigate', 'refresh'])

const onlinePercent = computed(() => props.vehicleStats?.total
  ? Math.round(100 * props.vehicleStats.online / props.vehicleStats.total)
  : 0
)
</script>

<style scoped>
.overview-header,
.overview-label {
  display: flex;
  align-items: center;
  gap: 8px;
}

.overview-header {
  justify-content: space-between;
  margin-bottom: 12px;
}

.overview-header .ux-section-title {
  margin: 0;
}

.overview-refresh {
  min-height: 36px;
  margin: 0;
  padding: 0 14px;
  border: 1px solid #d7e1ea;
  border-radius: 8px;
  background: #fff;
  color: #096a74;
  font-size: 13px;
  line-height: 34px;
}

.overview-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 12px;
}

@media (min-width: 960px) {
  .overview-grid {
    grid-template-columns: repeat(4, minmax(0, 1fr));
  }
}

.overview-card {
  display: flex;
  flex-direction: column;
  align-items: flex-start;
  gap: 9px;
  min-width: 0;
  min-height: 110px;
  margin: 0;
  padding: 14px;
  border: 1px solid #e2e8f0;
  border-radius: 12px;
  background: #fff;
  color: #172033;
  text-align: left;
  line-height: 1.4;
}

.overview-card::after,
.overview-refresh::after {
  border: 0;
}

.overview-label {
  color: #44536a;
  font-size: 13px;
}

.overview-value {
  max-width: 100%;
  overflow-wrap: anywhere;
  font-size: 24px;
  font-weight: 750;
  font-variant-numeric: tabular-nums;
}

.overview-vehicle {
  width: 100%;
}

.overview-track {
  height: 6px;
  margin-bottom: 6px;
  overflow: hidden;
  border-radius: 4px;
  background: #e2e8f0;
}

.overview-online {
  height: 100%;
  background: #099579;
}

.overview-legend {
  display: flex;
  flex-wrap: wrap;
  gap: 4px 8px;
  color: #58687b;
  font-size: 11px;
}

.overview-online-text {
  color: #087a67;
}

.overview-error {
  display: block;
  margin-top: 12px;
  color: #b42318;
  font-size: 13px;
}
</style>
