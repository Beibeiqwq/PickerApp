<template>
  <UxShell title="小车实时状态" show-back>
    <view class="ux-content">
      <view v-if="!vehicleId" class="ux-summary-card">
        <view class="ux-result-icon">
          <UxIcon name="alert" :size="44" />
        </view>
        <text class="ux-summary-title">请选择小车</text>
        <text class="ux-summary-value">-</text>
        <text class="ux-summary-desc">请从小车详情页进入实时状态。</text>
      </view>

      <template v-else>
        <RouteMiniMap :vehicle-id="vehicleId" :status="status" :stream-connected="streamConnected" />
        <view class="ux-split-layout status-layout">
          <view class="ux-split-panel">
            <view class="status-hero" :class="overallTone">
              <view>
                <text class="status-label">总体状态</text>
                <text class="status-value">{{ status.overall.text }}</text>
                <text class="status-time">更新时间 {{ status.updatedAt }}</text>
              </view>
              <view class="connect-pill" :class="{ connected: streamConnected }">
                {{ streamConnected ? '实时连接' : '等待连接' }}
              </view>
            </view>

            <view v-if="status.depositBlocked" class="blocked-card">
              <view class="blocked-icon">
                <UxIcon name="wallet" :size="34" />
              </view>
              <view class="blocked-body">
                <text class="blocked-title">押金未缴，小车暂不可用</text>
                <text class="blocked-desc">{{ status.depositMessage || '请先完成押金缴纳后再使用小车。' }}</text>
              </view>
              <button class="blocked-button" @click="goDeposit">缴纳</button>
            </view>

            <view v-if="status.billingBlocked" class="blocked-card">
              <view class="blocked-body">
                <text class="blocked-title">小车欠费</text>
                <text class="blocked-desc">{{ status.billingMessage || '请检查账户余额及扣费记录。' }}</text>
              </view>
              <button class="blocked-button" @click="goBalance">查看账户</button>
            </view>

            <view class="ux-metric-grid">
              <view class="ux-metric-card">
                <view class="metric-icon">
                  <UxIcon name="battery" :size="34" />
                </view>
                <text class="ux-metric-value">{{ batteryText }}</text>
                <text class="ux-metric-label">电池电量</text>
                <view class="ux-progress">
                  <view class="ux-progress-fill" :style="{ width: batteryWidth }"></view>
                </view>
              </view>
              <view class="ux-metric-card">
                <view class="metric-icon">
                  <UxIcon name="egg" :size="34" />
                </view>
                <text class="ux-metric-value">{{ pickupCount }}</text>
                <text class="ux-metric-label">取货数量</text>
              </view>
              <view class="ux-metric-card">
                <view class="metric-icon">
                  <UxIcon name="weight" :size="34" />
                </view>
                <text class="ux-metric-value">{{ weightText }}</text>
                <text class="ux-metric-label">总重量</text>
              </view>
              <view class="ux-metric-card">
                <view class="metric-icon">
                  <UxIcon name="package" :size="34" />
                </view>
                <text class="ux-metric-value">{{ loadRateText }}</text>
                <text class="ux-metric-label">负载率</text>
              </view>
            </view>

            <view class="ux-card">
              <text class="ux-section-title">异常摘要</text>
              <view class="summary-list">
                <text v-for="item in problemSummary" :key="item" class="summary-item">{{ item }}</text>
              </view>
            </view>
          </view>
          <view class="ux-split-panel">
            <view class="ux-card">
              <text class="ux-section-title">外设状态</text>
              <view v-if="status.devices.length === 0" class="empty">暂无外设数据</view>
              <view v-for="device in status.devices" :key="device.name" class="ux-info-row">
                <text class="ux-info-label">{{ formatStatusName(device.name) }}</text>
                <text class="status-level-badge" :class="levelTone(device.level)">{{ levelText(device.level) }}</text>
              </view>
            </view>

            <view class="ux-grid-two status-panels">
              <view class="ux-card">
                <text class="ux-section-title">机械臂状态</text>
                <view class="ux-info-row">
                  <text class="ux-info-label">状态</text>
                  <text class="status-level-badge" :class="levelTone(status.arm.level)">{{ levelText(status.arm.level) }}</text>
                </view>
                <view class="ux-info-row">
                  <text class="ux-info-label">故障设备</text>
                  <text class="ux-info-value">{{ formatStatusNames(status.arm.armName) }}</text>
                </view>
                <view class="ux-info-row">
                  <text class="ux-info-label">故障位</text>
                  <text class="ux-info-value">{{ formatFaultBits(status.arm.faultBits) }}</text>
                </view>
              </view>

              <view class="ux-card">
                <text class="ux-section-title">导航状态</text>
                <view class="ux-info-row">
                  <text class="ux-info-label">导航服务</text>
                  <text class="ux-info-value">{{ status.route.actionServerAvailable ? '可用' : '不可用' }}</text>
                </view>
                <view class="ux-info-row">
                  <text class="ux-info-label">状态</text>
                  <text class="ux-info-value">{{ status.route.state }}</text>
                </view>
                <view class="ux-info-row">
                  <text class="ux-info-label">阶段</text>
                  <text class="ux-info-value">{{ status.route.stage }}</text>
                </view>
                <view class="ux-info-row">
                  <text class="ux-info-label">节点</text>
                  <text class="ux-info-value">{{ status.route.lastNodeId }} -> {{ status.route.nextNodeId }}</text>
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
import { onLoad } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import RouteMiniMap from '../../components/route-map/RouteMiniMap.vue'
import { getUxRoute } from '../../data/uxbox'
import { useVehicleStatus } from '../../composables/useVehicleStatus'
import {
  buildProblemSummary,
  formatFaultBits,
  formatPercent,
  formatStatusName,
  formatStatusNames
} from '../../utils/status'

const vehicleId = ref('')
const { status, streamConnected } = useVehicleStatus(vehicleId)

const batteryText = computed(() => formatPercent(status.value.battery.percent))
const batteryWidth = computed(() => {
  const percent = status.value.battery.percent
  return typeof percent === 'number' && !Number.isNaN(percent) ? `${percent}%` : '0%'
})
const pickupCount = computed(() => status.value.collectedEggsToday ?? status.value.eggCount ?? status.value.pickupCount ?? '-')
const weightText = computed(() => {
  if (status.value.weightOverload) return '超载'
  return status.value.weightValid && typeof status.value.totalWeightKg === 'number'
    ? status.value.totalWeightKg.toFixed(2) + ' kg'
    : '-'
})
const loadRateText = computed(() => {
  if (status.value.weightOverload) return '超载'
  return status.value.weightValid ? formatPercent(status.value.loadRatePercent) : '-'
})
const problemSummary = computed(() => buildProblemSummary(status.value))
const overallTone = computed(() => {
  const level = String(status.value.overall.level || '').toUpperCase()
  if (level === 'OK') return 'ok'
  if (!level || level === 'UNKNOWN') return 'unknown'
  return 'danger'
})

onLoad((options) => {
  vehicleId.value = options.vehicleId || options.id || ''
})

function levelText(level) {
  const value = String(level || '').toUpperCase()
  if (value === 'OK') return '正常'
  if (!value || value === 'UNKNOWN') return '未知'
  return '异常'
}

function levelTone(level) {
  const value = String(level || '').toUpperCase()
  if (value === 'OK') return 'ok'
  if (!value || value === 'UNKNOWN') return 'unknown'
  return 'danger'
}

function goBalance() {
  uni.navigateTo({ url: getUxRoute('account_balance') })
}

function goDeposit() {
  uni.navigateTo({ url: `${getUxRoute('picker_robot_deposit_info')}?vehicleId=${vehicleId.value}` })
}
</script>

<style scoped>
.status-layout {
  margin-top: 32rpx;
}

.status-panels {
  margin-bottom: 22rpx;
}

@media (min-width: 1024px) and (max-width: 1199px) {
  .status-panels.ux-grid-two {
    grid-template-columns: minmax(0, 1fr);
  }
}

.status-hero {
  margin-bottom: 22rpx;
  padding: 30rpx;
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 20rpx;
  border-radius: 16rpx;
  color: #ffffff;
  background: #0f8f99;
}

.status-hero.warn {
  background: #d97706;
}

.status-hero.danger {
  background: #dc2626;
}

.status-hero.unknown {
  background: #64748b;
}

.blocked-card {
  margin-bottom: 22rpx;
  padding: 22rpx;
  display: flex;
  align-items: center;
  gap: 16rpx;
  border: 1rpx solid #fed7aa;
  border-radius: 16rpx;
  background: #fff7ed;
}

.blocked-icon {
  width: 64rpx;
  height: 64rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #ffedd5;
  color: #c2410c;
  flex-shrink: 0;
}

.blocked-body {
  flex: 1;
  min-width: 0;
}

.blocked-title {
  display: block;
  color: #9a3412;
  font-size: 27rpx;
  font-weight: 900;
}

.blocked-desc {
  display: block;
  margin-top: 6rpx;
  color: #c2410c;
  font-size: 23rpx;
  line-height: 1.4;
}

.blocked-button {
  width: 108rpx;
  height: 60rpx;
  margin: 0;
  border-radius: 16rpx;
  background: #f97316;
  color: #ffffff;
  font-size: 24rpx;
  font-weight: 800;
  flex-shrink: 0;
}

.status-label,
.status-time {
  display: block;
  font-size: 24rpx;
  opacity: 0.9;
}

.status-value {
  display: block;
  margin: 14rpx 0;
  font-size: 48rpx;
  font-weight: 900;
}

.connect-pill {
  flex-shrink: 0;
  padding: 10rpx 16rpx;
  border-radius: 999rpx;
  background: rgba(255, 255, 255, 0.18);
  font-size: 22rpx;
  font-weight: 800;
}

.connect-pill.connected {
  background: rgba(255, 255, 255, 0.28);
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

.summary-list {
  display: flex;
  flex-wrap: wrap;
  gap: 12rpx;
}

.summary-item {
  padding: 10rpx 14rpx;
  border-radius: 16rpx;
  background: #ecfeff;
  color: #0f8f99;
  font-size: 23rpx;
  font-weight: 800;
}

.status-level-badge {
  min-width: 96rpx;
  height: 44rpx;
  padding: 0 16rpx;
  border: 1rpx solid transparent;
  border-radius: 999rpx;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  font-size: 23rpx;
  font-weight: 900;
  line-height: 1;
  box-sizing: border-box;
}

.status-level-badge.ok {
  border-color: #bbf7d0;
  background: #dcfce7;
  color: #15803d;
}

.status-level-badge.danger {
  border-color: #fecaca;
  background: #fee2e2;
  color: #b91c1c;
}

.status-level-badge.unknown {
  border-color: #e2e8f0;
  background: #f1f5f9;
  color: #64748b;
}

.empty {
  color: #98a2b3;
  font-size: 25rpx;
}
</style>
