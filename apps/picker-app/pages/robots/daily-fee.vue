<template>
  <UxShell title="日常扣费详情" show-back>
    <view class="ux-content daily-fee-content">
      <view class="ux-split-layout">
        <view class="ux-split-panel">
          <view class="daily-info-card">
            <view class="daily-info-head">
              <view class="daily-info-title-block">
                <text class="daily-card-title">小车信息</text>
                <text class="daily-card-subtitle">{{ vehicleSnText }}</text>
              </view>
              <text class="daily-vehicle-badge">{{ vehicleBadgeText }}</text>
            </view>

            <view class="daily-balance-row">
              <text class="daily-balance-label">当前账户余额</text>
              <text class="daily-balance-value">¥{{ moneyText(balanceCents) }}</text>
            </view>
            <view class="daily-balance-row month">
              <text class="daily-balance-label">本月累计扣费</text>
              <text class="daily-month-value">¥{{ moneyText(monthFeeCents) }}</text>
            </view>
          </view>

          <view class="daily-total-card">
            <view class="daily-total-row">
              <text class="daily-total-label">总记录数</text>
              <text class="daily-total-value">{{ feeItems.length }}</text>
            </view>
            <view class="daily-total-row">
              <text class="daily-total-label">平均日费用</text>
              <text class="daily-total-value">¥{{ moneyText(averageFeeCents) }}</text>
            </view>
            <view class="daily-total-row" v-if="vehicleOverdueCents > 0">
              <text class="daily-total-label">当前欠费</text>
              <text class="daily-total-value danger">¥{{ moneyText(vehicleOverdueCents) }}</text>
            </view>
          </view>

          <view class="daily-actions">
            <button class="daily-button daily-button-ghost" @click="goBack">
              <text>返回</text>
            </button>
            <button v-if="features?.simulatedRecharge" class="daily-button daily-button-primary" @click="goRecharge">
              <UxIcon name="plus" :size="26" />
              <text>充值</text>
            </button>
          </view>
        </view>
        <view class="ux-split-panel">
          <view class="daily-section-head">
            <text class="daily-section-title">扣费记录</text>
            <button class="daily-refresh-button" :loading="loading" @click="loadFees">刷新</button>
          </view>

          <view v-if="loading" class="daily-empty">正在加载后端数据...</view>
          <view v-else-if="feeItems.length === 0" class="daily-empty">暂无扣费记录</view>

          <template v-else>
            <view v-for="item in feeItems" :key="item.id" class="daily-record-card">
              <view class="daily-record-main">
                <view class="daily-record-left">
                  <view class="daily-date-row">
                    <UxIcon name="calendar" :size="28" />
                    <text class="daily-record-date">{{ formatDate(item.createdAt) }}</text>
                  </view>
                  <text class="daily-record-source">{{ transactionSourceText(item) }}</text>
                  <text class="daily-record-balance">账户余额：¥{{ moneyText(item.balanceAfterCents) }}</text>
                </view>
                <view class="daily-record-right">
                  <text class="daily-record-amount">-¥{{ moneyText(Math.abs(item.amountCents)) }}</text>
                  <text class="daily-record-code">{{ recordCode(item) }}</text>
                </view>
              </view>
              <view class="daily-change-row">
                <text class="daily-change-label">余额变动</text>
                <text class="daily-change-value">↓ ¥{{ moneyText(Math.abs(item.amountCents)) }}</text>
              </view>
            </view>
          </template>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { useCustomerFeatures } from '../../stores/features'
import { computed, onMounted, reactive, ref } from 'vue'
import { onLoad } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute } from '../../data/uxbox'
import { fetchBilling, fetchProfile, fetchTransactions } from '../../services/profileApi'
import { fetchVehicles } from '../../services/vehicleApi'

const { features } = useCustomerFeatures()
const vehicleId = ref('')
const transactions = ref([])
const vehicles = ref([])
const balanceCents = ref(0)
const loading = ref(false)
const billing = reactive({
  totalOverdueCents: 0,
  overdueCount: 0,
  overdueItems: []
})

const feeItems = computed(() => transactions.value.filter((item) => {
  if (Number(item.amountCents || 0) >= 0) return false
  if (!item.source?.vehicleId) return false
  if (!vehicleId.value) return true
  return item.source.vehicleId === vehicleId.value
}))
const currentVehicle = computed(() => {
  const target = vehicles.value.find((item) => item.id === vehicleId.value)
  if (target) return target

  const source = feeItems.value[0]?.source
  if (source) {
    return {
      id: source.vehicleId,
      name: source.vehicleName,
      sn: source.vehicleSn
    }
  }

  return {
    id: vehicleId.value,
    name: '',
    sn: ''
  }
})
const vehicleSnText = computed(() => currentVehicle.value.sn || '-')
const vehicleBadgeText = computed(() => currentVehicle.value.name || '-')
const monthFeeCents = computed(() => feeItems.value.reduce((sum, item) => {
  return isCurrentMonth(item.createdAt) ? sum + Math.abs(Number(item.amountCents || 0)) : sum
}, 0))
const averageFeeCents = computed(() => {
  if (feeItems.value.length === 0) return 0
  const total = feeItems.value.reduce((sum, item) => sum + Math.abs(Number(item.amountCents || 0)), 0)
  return Math.round(total / feeItems.value.length)
})
const vehicleOverdueCents = computed(() => {
  if (!vehicleId.value) return Number(billing.totalOverdueCents || 0)
  return (billing.overdueItems || [])
    .filter((item) => item.vehicleId === vehicleId.value)
    .reduce((sum, item) => sum + Number(item.amountCents || 0), 0)
})

onLoad((options) => {
  vehicleId.value = options.vehicleId || options.id || ''
})

onMounted(loadFees)

async function loadFees() {
  loading.value = true
  try {
    const [profile, billingData, transactionData, vehicleData] = await Promise.all([
      fetchProfile(),
      fetchBilling(),
      fetchTransactions({ limit: 80, offset: 0 }),
      fetchVehicles()
    ])
    balanceCents.value = Number(profile?.balanceCents || 0)
    Object.assign(billing, billingData || {})
    transactions.value = transactionData.items || []
    vehicles.value = vehicleData.items || []
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function goBack() {
  uni.navigateBack({
    fail: () => {
      const query = vehicleId.value ? `?vehicleId=${vehicleId.value}` : ''
      uni.navigateTo({ url: `${getUxRoute('picker_robot_rental_status')}${query}` })
    }
  })
}

function goRecharge() {
  uni.navigateTo({ url: `${getUxRoute('top_up_account')}?balanceCents=${balanceCents.value}` })
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

function transactionSourceText(item) {
  return item.source?.text || item.remark || '车辆日常扣费'
}

function recordCode(item) {
  return item.source?.orderNo || item.orderNo || item.source?.periodKey || item.id || '-'
}

function formatDate(value) {
  const date = parseDate(value)
  if (!date) return '-'
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`
}

function parseDate(value) {
  if (!value) return null
  const date = new Date(value)
  return Number.isNaN(date.getTime()) ? null : date
}

function isCurrentMonth(value) {
  const date = parseDate(value)
  if (!date) return false
  const now = new Date()
  return date.getFullYear() === now.getFullYear() && date.getMonth() === now.getMonth()
}
</script>

<style scoped>
.daily-fee-content {
  width: 100%;
  margin: 0 auto;
  box-sizing: border-box;
}

.daily-info-card,
.daily-record-card,
.daily-total-card,
.daily-empty {
  width: 100%;
  margin-bottom: 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 24rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
  overflow: hidden;
}

.daily-info-card {
  padding: 26rpx;
}

.daily-info-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 18rpx;
  margin-bottom: 22rpx;
}

.daily-info-title-block {
  flex: 1;
  min-width: 0;
}

.daily-card-title,
.daily-card-subtitle,
.daily-balance-label,
.daily-balance-value,
.daily-month-value,
.daily-section-title,
.daily-record-date,
.daily-record-source,
.daily-record-balance,
.daily-record-amount,
.daily-record-code,
.daily-total-label,
.daily-total-value {
  display: block;
}

.daily-card-title {
  color: #172033;
  font-size: 30rpx;
  font-weight: 900;
  line-height: 1.25;
}

.daily-card-subtitle {
  margin-top: 8rpx;
  color: #697586;
  font-size: 23rpx;
  line-height: 1.35;
  word-break: break-all;
}

.daily-vehicle-badge {
  flex-shrink: 0;
  max-width: 210rpx;
  padding: 8rpx 18rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 999rpx;
  color: #172033;
  font-size: 22rpx;
  font-weight: 900;
  line-height: 1.2;
  text-align: center;
  word-break: break-all;
}

.daily-balance-row {
  min-height: 86rpx;
  padding: 0 20rpx;
  border-radius: 20rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
  background: #f1f5f9;
}

.daily-balance-row.month {
  margin-top: 18rpx;
  background: #fff7ed;
}

.daily-balance-label {
  color: #697586;
  font-size: 25rpx;
  line-height: 1.25;
}

.daily-balance-value {
  color: #0f8f99;
  font-size: 38rpx;
  font-weight: 900;
  line-height: 1.1;
}

.daily-month-value {
  color: #ea580c;
  font-size: 34rpx;
  font-weight: 900;
  line-height: 1.1;
}

.daily-section-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
  margin: 0 0 16rpx;
}

.daily-section-title {
  color: #172033;
  font-size: 27rpx;
  font-weight: 900;
}

.daily-refresh-button {
  width: 112rpx;
  height: 58rpx;
  min-height: 58rpx;
  margin: 0;
  padding: 0;
  border: 1rpx solid #d7dee8;
  border-radius: 999rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #ffffff;
  color: #0f8f99;
  font-size: 23rpx;
  font-weight: 900;
  line-height: 1;
  box-sizing: border-box;
}

.daily-empty {
  padding: 28rpx;
  color: #697586;
  font-size: 26rpx;
  text-align: center;
}

.daily-record-card {
  padding: 24rpx;
}

.daily-record-main {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 18rpx;
}

.daily-record-left {
  flex: 1;
  min-width: 0;
}

.daily-date-row {
  display: flex;
  align-items: center;
  gap: 10rpx;
  color: #697586;
}

.daily-record-date {
  color: #172033;
  font-size: 26rpx;
  font-weight: 900;
  line-height: 1.25;
}

.daily-record-source {
  margin-top: 8rpx;
  color: #697586;
  font-size: 22rpx;
  line-height: 1.4;
  word-break: break-all;
}

.daily-record-balance {
  margin-top: 8rpx;
  color: #697586;
  font-size: 22rpx;
  line-height: 1.35;
}

.daily-record-right {
  flex-shrink: 0;
  max-width: 220rpx;
  text-align: right;
}

.daily-record-amount {
  color: #dc2626;
  font-size: 34rpx;
  font-weight: 900;
  line-height: 1.1;
}

.daily-record-code {
  margin-top: 8rpx;
  color: #697586;
  font-size: 21rpx;
  line-height: 1.25;
  word-break: break-all;
}

.daily-change-row {
  min-height: 66rpx;
  margin-top: 20rpx;
  padding-top: 20rpx;
  border-top: 1rpx solid #edf1f5;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
}

.daily-change-label {
  color: #697586;
  font-size: 22rpx;
}

.daily-change-value {
  color: #dc2626;
  font-size: 24rpx;
  font-weight: 900;
}

.daily-total-card {
  padding: 24rpx;
  background: linear-gradient(135deg, rgba(6, 182, 212, 0.08), rgba(20, 184, 166, 0.08));
}

.daily-total-row {
  min-height: 58rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
}

.daily-total-label {
  color: #697586;
  font-size: 25rpx;
}

.daily-total-value {
  color: #172033;
  font-size: 25rpx;
  font-weight: 900;
  text-align: right;
}

.daily-total-value.danger {
  color: #dc2626;
}

.daily-actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18rpx;
  padding: 10rpx 0 20rpx;
}

.daily-button {
  height: 82rpx;
  min-height: 82rpx;
  margin: 0;
  padding: 0 24rpx;
  border-radius: 999rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10rpx;
  font-size: 28rpx;
  font-weight: 900;
  line-height: 1;
  box-sizing: border-box;
}

.daily-button-ghost {
  border: 1rpx solid #d7dee8;
  background: #ffffff;
  color: #172033;
}

.daily-button-primary {
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
}
</style>
