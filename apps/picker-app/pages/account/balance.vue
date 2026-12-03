<template>
  <UxShell title="我的账户余额" active-tab="profile" show-back>
    <view class="ux-content">
      <view class="ux-split-layout">
        <view class="ux-split-panel">
          <view class="account-hero">
            <text class="account-label">当前余额</text>
            <text class="account-balance">¥{{ moneyText(balanceCents) }}</text>
            <text class="account-desc">用于小车租赁、日常扣费和欠费补扣</text>
          </view>

          <view class="account-actions">
            <button v-if="features?.simulatedRecharge" class="ux-action-button" @click="goRecharge">账户充值</button>
            <button class="ux-action-button ghost" @click="goHistory">充值历史</button>
          </view>

          <view class="ux-card">
            <text class="ux-section-title">账户概览</text>
            <view class="ux-info-row">
              <text class="ux-info-label">可用余额</text>
              <text class="ux-info-value">¥{{ moneyText(balanceCents) }}</text>
            </view>
            <view class="ux-info-row">
              <text class="ux-info-label">当前欠费</text>
              <text class="ux-info-value">¥{{ moneyText(billing.totalOverdueCents) }}</text>
            </view>
            <view class="ux-info-row">
              <text class="ux-info-label">应缴押金</text>
              <text class="ux-info-value">¥{{ moneyText(depositSummary.amountCents) }}</text>
            </view>
            <view class="ux-info-row">
              <text class="ux-info-label">已缴押金</text>
              <text class="ux-info-value">¥{{ moneyText(depositSummary.paidCents) }}</text>
            </view>
            <view class="ux-info-row">
              <text class="ux-info-label">待缴押金</text>
              <text class="ux-info-value">¥{{ moneyText(depositSummary.pendingCents) }} / {{ depositSummary.count }} 条</text>
            </view>
          </view>
        </view>
        <view class="ux-split-panel">
          <view class="ux-card">
            <text class="ux-section-title">完整扣费记录</text>
            <view v-if="loading" class="empty">正在加载后端数据...</view>
            <view v-else-if="transactions.length === 0" class="empty">暂无扣费记录</view>
            <view v-for="item in transactions" :key="item.id" class="account-row">
              <view class="account-row-main">
                <text class="account-row-title">{{ item.title }}</text>
                <text class="account-row-desc">{{ formatTime(item.createdAt) }} · {{ transactionSourceText(item) }}</text>
                <text v-if="orderNoText(item)" class="account-row-order">订单 {{ orderNoText(item) }}</text>
              </view>
              <view class="account-row-amount">
                <text :class="transactionAmountClass(item)">{{ transactionAmountText(item) }}</text>
                <text class="account-row-balance">余额 ¥{{ moneyText(item.balanceAfterCents) }}</text>
              </view>
            </view>
          </view>

          <button
            v-if="hasMore"
            class="load-more-button"
            :loading="loadingMore"
            @click="loadMore"
          >
            加载更多
          </button>
          <text v-else-if="transactions.length > 0" class="end-text">已显示全部扣费记录</text>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { useCustomerFeatures } from '../../stores/features'
import { computed, onMounted, reactive, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import { getUxRoute } from '../../data/uxbox'
import { fetchDeposits } from '../../services/businessApi'
import { fetchBilling, fetchProfile, fetchTransactions } from '../../services/profileApi'

const { features } = useCustomerFeatures()
const PAGE_SIZE = 20
const balanceCents = ref(0)
const transactions = ref([])
const deposits = ref([])
const loading = ref(false)
const loadingMore = ref(false)
const hasMore = ref(false)
const billing = reactive({
  totalOverdueCents: 0,
  overdueCount: 0
})
const depositSummary = computed(() => {
  const amountCents = deposits.value.reduce((sum, item) => {
    if (['refunded', 'waived'].includes(item.status)) return sum
    return sum + Number(item.amountCents || 0)
  }, 0)
  const paidCents = deposits.value.reduce((sum, item) => sum + Number(item.paidCents || 0), 0)
  const pendingCents = deposits.value.reduce((sum, item) => sum + pendingDepositCents(item), 0)
  const pendingItems = deposits.value.filter((item) => pendingDepositCents(item) > 0)
  return {
    amountCents,
    paidCents,
    pendingCents,
    count: pendingItems.length
  }
})

onMounted(loadAccount)

async function loadAccount() {
  loading.value = true
  try {
    const [profile, billingData, transactionData, depositItems] = await Promise.all([
      fetchProfile(),
      fetchBilling(),
      fetchTransactions({ limit: PAGE_SIZE, offset: 0, type: 'deduct' }),
      fetchDeposits()
    ])
    balanceCents.value = Number(profile?.balanceCents || 0)
    Object.assign(billing, billingData || {})
    transactions.value = transactionData.items || []
    hasMore.value = Boolean(transactionData.page?.hasMore)
    deposits.value = depositItems || []
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

async function loadMore() {
  if (loadingMore.value || !hasMore.value) return

  loadingMore.value = true
  try {
    const data = await fetchTransactions({
      limit: PAGE_SIZE,
      offset: transactions.value.length,
      type: 'deduct'
    })
    transactions.value = transactions.value.concat(data.items || [])
    hasMore.value = Boolean(data.page?.hasMore)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loadingMore.value = false
  }
}

function goRecharge() {
  uni.navigateTo({ url: `${getUxRoute('top_up_account')}?balanceCents=${balanceCents.value}` })
}

function goHistory() {
  uni.navigateTo({ url: getUxRoute('recharge_history') })
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

function pendingDepositCents(item) {
  if (item.pendingCents !== undefined) return Number(item.pendingCents || 0)
  return Math.max(0, Number(item.amountCents || 0) - Number(item.paidCents || 0))
}

function transactionSourceText(item) {
  return item.source?.text || item.remark || typeText(item.type)
}

function orderNoText(item) {
  return item.orderNo || item.source?.orderNo || ''
}

function typeText(type) {
  const map = {
    recharge: '充值',
    deduct: '扣费',
    adjust: '调整'
  }
  return map[type] || '交易'
}

function amountValue(item) {
  return Number(item.amountCents || 0)
}

function transactionAmountClass(item) {
  return amountValue(item) >= 0 ? 'amount-plus' : 'amount-minus'
}

function transactionAmountText(item) {
  const amount = amountValue(item)
  return `${amount >= 0 ? '+' : '-'}¥${moneyText(Math.abs(amount))}`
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
.account-hero {
  margin-bottom: 22rpx;
  padding: 36rpx 30rpx;
  border-radius: 16rpx;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
}

.account-label,
.account-desc {
  display: block;
  color: rgba(255, 255, 255, 0.86);
  font-size: 24rpx;
}

.account-balance {
  display: block;
  margin: 12rpx 0 8rpx;
  font-size: 64rpx;
  font-weight: 900;
}

.account-actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18rpx;
  margin-bottom: 22rpx;
}

.account-actions .ux-action-button {
  margin: 0;
  padding: 0 12rpx;
}

.account-row {
  min-height: 86rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
  border-top: 1rpx solid #edf1f5;
}

.account-row:first-of-type {
  border-top: 0;
}

.account-row-main {
  overflow-wrap: anywhere;
  flex: 1;
  min-width: 0;
  padding: 12rpx 0;
}

.account-row-title {
  display: block;
  color: #172033;
  font-size: 26rpx;
  font-weight: 800;
}

.account-row-desc {
  display: block;
  margin-top: 6rpx;
  color: #697586;
  font-size: 22rpx;
  line-height: 1.35;
  word-break: break-all;
}

.account-row-order {
  display: inline-flex;
  margin-top: 8rpx;
  padding: 6rpx 12rpx;
  border-radius: 999rpx;
  background: #f1f5f9;
  color: #334155;
  font-size: 21rpx;
  font-weight: 800;
  line-height: 1;
}

.account-row-amount {
  flex-shrink: 0;
  text-align: right;
}

.account-row-balance {
  display: block;
  margin-top: 8rpx;
  color: #697586;
  font-size: 21rpx;
}

.empty {
  padding: 18rpx 0 4rpx;
  color: #98a2b3;
  font-size: 25rpx;
}

.amount-plus,
.amount-minus {
  flex-shrink: 0;
  font-size: 28rpx;
  font-weight: 900;
}

.amount-plus {
  color: #16a34a;
}

.amount-minus {
  color: #dc2626;
}

.load-more-button {
  width: 100%;
  height: 84rpx;
  margin: 8rpx 0 0;
  border: 1rpx solid #cbd5e1;
  border-radius: 16rpx;
  background: #ffffff;
  color: #334155;
  font-size: 28rpx;
}

.end-text {
  display: block;
  padding: 12rpx 0 4rpx;
  color: #697586;
  font-size: 22rpx;
  text-align: center;
}
</style>
