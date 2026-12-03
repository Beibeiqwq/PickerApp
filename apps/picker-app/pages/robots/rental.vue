<template>
  <UxShell title="小车租赁状态" show-back>
    <view class="ux-content">
      <view class="refresh-row">
        <button class="refresh-button" :loading="loading" @click="loadVehicles">
          <UxIcon name="activity" :size="26" />
          <text>刷新</text>
        </button>
      </view>

      <view class="overview-card">
        <text class="ux-section-title">租赁概览</text>
        <view class="overview-grid">
          <view class="overview-item">
            <text class="overview-label">活跃小车</text>
            <text class="overview-value">{{ activeCount }}</text>
          </view>
          <view class="overview-item warning">
            <text class="overview-label">欠费小车</text>
            <text class="overview-value">{{ overdueCount }}</text>
          </view>
        </view>
      </view>

      <view v-if="loading" class="empty-card">正在加载后端数据...</view>
      <view v-else-if="filteredVehicles.length === 0" class="empty-card">暂无租赁小车数据</view>

      <view class="ux-grid-two">
        <view
          v-for="item in filteredVehicles"
          :key="item.id"
          class="rental-card"
          :class="{ danger: isOverdue(item) }"
        >
          <view class="card-head">
            <view class="card-title-block">
              <text class="rental-title">{{ item.sn || item.name || '小车' }}</text>
              <text class="rental-desc">{{ feeText(item) }}</text>
            </view>
            <text class="rental-badge" :class="rentalStatusClass(item)">
              {{ rentalStatusText(item) }}
            </text>
          </view>

          <view class="rental-date-grid">
            <view class="date-cell">
              <text class="date-label">租赁开始</text>
              <text class="date-value">{{ dateText(item.bindingStartedAt) }}</text>
            </view>
            <view class="date-cell">
              <text class="date-label">租赁截止</text>
              <picker v-if="features?.selfLeaseEditing" mode="date" :value="dateInputValue(item.leaseExpiresAt)" :disabled="Boolean(savingLeaseVehicleId)" @change="handleLeaseDateChange(item, $event)">
                <view class="date-picker-inline">
                  <text class="date-value">{{ dateText(item.leaseExpiresAt) || '长期租赁' }}</text>
                </view>
              </picker>
              <text v-else class="date-value">{{ dateText(item.leaseExpiresAt) || '长期租赁' }}</text>
              <button
                v-if="features?.selfLeaseEditing && item.leaseExpiresAt"
                class="clear-lease-button"
                :loading="savingLeaseVehicleId === item.id"
                :disabled="Boolean(savingLeaseVehicleId)"
                @click="clearLeaseDate(item)"
              >
                设为长期
              </button>
            </view>
          </view>

          <view class="status-strip" :class="{ danger: isOverdue(item), warning: !isOverdue(item) && isLeaseExpired(item), muted: !item.leaseExpiresAt }">
            <text>{{ leaseTimeText(item) }}</text>
            <UxIcon :name="isOverdue(item) || isLeaseExpired(item) ? 'alert' : 'activity'" :size="28" />
          </view>

          <view class="action-grid">
            <button class="action-button ghost" @click="goDailyFee(item)">
              <UxIcon name="list" :size="24" />
              <text>扣费</text>
            </button>
            <button class="action-button ghost" @click="goDeposit(item)">
              <UxIcon name="card" :size="24" />
              <text>押金</text>
            </button>
            <button v-if="features?.simulatedRecharge" class="action-button primary" @click="goRecharge">
              <UxIcon name="plus" :size="24" />
              <text>充值</text>
            </button>
          </view>
        </view>
      </view>

      <view class="bottom-actions">
        <button class="bottom-button ghost" @click="goBackToDetail">返回小车详情</button>
        <button v-if="features?.simulatedRecharge" class="bottom-button primary" @click="goRecharge">充值账户</button>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { useCustomerFeatures } from '../../stores/features'
import { computed, onMounted, ref } from 'vue'
import { onLoad } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute } from '../../data/uxbox'
import { fetchVehicles, updateVehicleLease } from '../../services/vehicleApi'

const { features, refreshCustomerFeatures } = useCustomerFeatures()
const vehicleId = ref('')
const vehicles = ref([])
const loading = ref(false)
const savingLeaseVehicleId = ref('')
const filteredVehicles = computed(() => {
  if (!vehicleId.value) return vehicles.value
  return vehicles.value.filter((item) => item.id === vehicleId.value)
})
const activeCount = computed(() => filteredVehicles.value.filter((item) => !isOverdue(item) && !isLeaseExpired(item)).length)
const overdueCount = computed(() => filteredVehicles.value.filter((item) => isOverdue(item)).length)

onLoad((options) => {
  vehicleId.value = options.vehicleId || options.id || ''
})

onMounted(loadVehicles)

async function loadVehicles() {
  loading.value = true
  try {
    const data = await fetchVehicles()
    vehicles.value = data.items || []
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function feeText(item) {
  return `按天租赁费: ¥${moneyText(item.billingAmountCents)}/天`
}

function isOverdue(item) {
  return Boolean(item.billingBlocked) || Number(item.overdueCents || 0) > 0
}

function isLeaseExpired(item) {
  const leaseEnd = parseDate(item.leaseExpiresAt)
  if (!leaseEnd) return false
  const today = new Date()
  const todayStart = new Date(today.getFullYear(), today.getMonth(), today.getDate())
  const endDay = new Date(leaseEnd.getFullYear(), leaseEnd.getMonth(), leaseEnd.getDate())
  return endDay < todayStart
}

function rentalStatusText(item) {
  if (isOverdue(item)) return '欠费'
  if (isLeaseExpired(item)) return '已到期'
  return '正常'
}

function rentalStatusClass(item) {
  if (isOverdue(item)) return 'danger'
  if (isLeaseExpired(item)) return 'warning'
  return ''
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

function dateText(value) {
  const date = parseDate(value)
  if (!date) return ''
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`
}

function dateInputValue(value) {
  return dateText(value)
}

function parseDate(value) {
  if (!value) return null
  const text = String(value)
  const match = text.match(/^(\d{4})-(\d{2})-(\d{2})/)
  if (match) {
    const date = new Date(Number(match[1]), Number(match[2]) - 1, Number(match[3]))
    return Number.isNaN(date.getTime()) ? null : date
  }
  const date = new Date(value)
  return Number.isNaN(date.getTime()) ? null : date
}

function leaseTimeText(item) {
  if (isOverdue(item)) return '车辆欠费，已暂停使用'
  if (!item.leaseExpiresAt) return '长期租赁，按天扣费'

  const target = parseDate(item.leaseExpiresAt)
  if (!target) return `租赁截止 ${item.leaseExpiresAt}`

  const today = new Date()
  const start = new Date(today.getFullYear(), today.getMonth(), today.getDate()).getTime()
  const end = new Date(target.getFullYear(), target.getMonth(), target.getDate()).getTime()
  const diffDays = Math.ceil((end - start) / 86400000)

  if (diffDays < 0) {
    return `已逾期 ${Math.max(1, Math.abs(diffDays))} 天`
  }
  return `剩余 ${Math.max(0, diffDays)} 天`
}

async function handleLeaseDateChange(item, event) {
  const value = event.detail.value || ''
  await saveLeaseDate(item, value)
}

async function clearLeaseDate(item) {
  await saveLeaseDate(item, '')
}

async function saveLeaseDate(item, leaseExpiresAt) {
  if (!features.value?.selfLeaseEditing || !item?.id || savingLeaseVehicleId.value) return
  savingLeaseVehicleId.value = item.id
  try {
    const result = await updateVehicleLease(item.id, leaseExpiresAt)
    vehicles.value = vehicles.value.map((vehicle) => {
      if (vehicle.id !== item.id) return vehicle
      return {
        ...vehicle,
        leaseExpiresAt: result.leaseExpiresAt || null
      }
    })
    uni.showToast({ title: leaseExpiresAt ? '租期已更新' : '已设为长期租赁', icon: 'success' })
    await loadVehicles()
  } catch (error) {
    if (error.statusCode === 403) void refreshCustomerFeatures()
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    savingLeaseVehicleId.value = ''
  }
}

function goDailyFee(item) {
  uni.navigateTo({ url: `${getUxRoute('picker_robot_daily_fee_details')}?vehicleId=${item.id}` })
}

function goDeposit(item) {
  uni.navigateTo({ url: `${getUxRoute('picker_robot_deposit_info')}?vehicleId=${item.id}` })
}

function goRecharge() {
  uni.navigateTo({ url: getUxRoute('top_up_account') })
}

function goBackToDetail() {
  const target = filteredVehicles.value[0]
  if (!target) {
    uni.navigateBack()
    return
  }
  uni.navigateTo({
    url: `${getUxRoute('picker_robot_details')}?vehicleId=${target.id}&name=${encodeURIComponent(target.name || target.sn || '小车')}`
  })
}
</script>

<style scoped>
.refresh-row {
  display: flex;
  justify-content: flex-end;
  margin-bottom: 18rpx;
}

.refresh-button {
  min-width: 132rpx;
  height: 62rpx;
  margin: 0;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 8rpx;
  background: #ffffff;
  color: #172033;
  font-size: 24rpx;
  font-weight: 800;
}

.overview-card,
.rental-card,
.empty-card {
  padding: 24rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
}

.overview-card,
.empty-card {
  margin-bottom: 22rpx;
}

.rental-card {
  display: flex;
  flex-direction: column;
}

.overview-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18rpx;
  margin-top: 20rpx;
}

.overview-item {
  padding: 20rpx;
  border-radius: 16rpx;
  background: #ecfeff;
}

.overview-item.warning {
  background: #fff7ed;
}

.overview-label,
.date-label {
  display: block;
  color: #697586;
  font-size: 22rpx;
}

.overview-value {
  display: block;
  margin-top: 8rpx;
  color: #0f8f99;
  font-size: 44rpx;
  font-weight: 900;
}

.overview-item.warning .overview-value {
  color: #ea580c;
}

.empty-card {
  color: #697586;
  font-size: 26rpx;
}

.rental-card.danger {
  border-color: #fecaca;
  border-left: 8rpx solid #dc2626;
  background: #fff7f7;
}

.card-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 18rpx;
}

.card-title-block {
  flex: 1;
  min-width: 0;
}

.rental-title {
  display: block;
  color: #172033;
  font-size: 30rpx;
  font-weight: 900;
  line-height: 1.25;
  word-break: break-all;
}

.rental-desc {
  display: block;
  margin-top: 8rpx;
  color: #697586;
  font-size: 24rpx;
}

.rental-badge {
  flex-shrink: 0;
  padding: 8rpx 14rpx;
  border-radius: 999rpx;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
  font-size: 22rpx;
  font-weight: 800;
}

.rental-badge.danger {
  background: #dc2626;
  color: #ffffff;
}

.rental-badge.warning {
  background: #f97316;
  color: #ffffff;
}

.rental-date-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18rpx;
  margin-top: 22rpx;
  padding: 20rpx;
  border-radius: 16rpx;
  background: #f8fafc;
}

.date-value {
  display: block;
  margin-top: 8rpx;
  color: #172033;
  font-size: 25rpx;
  font-weight: 800;
}

.date-picker-inline {
  min-height: 48rpx;
}

.clear-lease-button {
  height: 48rpx;
  margin: 8rpx 0 0;
  padding: 0 12rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  background: #ffffff;
  color: #64748b;
  line-height: 48rpx;
  font-size: 22rpx;
  font-weight: 800;
}

.status-strip {
  min-height: 74rpx;
  margin-top: 18rpx;
  padding: 0 18rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  background: #ecfeff;
  color: #0f8f99;
  font-size: 25rpx;
  font-weight: 900;
}

.status-strip.danger {
  background: #fee2e2;
  color: #b91c1c;
}

.status-strip.warning {
  background: #ffedd5;
  color: #c2410c;
}

.status-strip.muted {
  background: #f1f5f9;
  color: #64748b;
}

.action-grid {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 12rpx;
  margin-top: auto;
  padding-top: 18rpx;
}

.action-button,
.bottom-button {
  min-width: 0;
  width: 100%;
  height: 72rpx;
  margin: 0;
  padding: 0 8rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 6rpx;
  font-size: 24rpx;
  font-weight: 800;
}

.action-button.ghost,
.bottom-button.ghost {
  border: 1rpx solid #d7dee8;
  background: #ffffff;
  color: #172033;
}

.action-button.primary,
.bottom-button.primary {
  border: 0;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
}

.bottom-actions {
  display: grid;
  margin-top: 22rpx;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18rpx;
  padding-bottom: 8rpx;
}

.bottom-button {
  height: 84rpx;
  font-size: 28rpx;
}
</style>
