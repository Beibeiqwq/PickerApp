<template>
  <UxShell title="全部交易记录" active-tab="profile" show-back>
    <view class="ux-content ux-content-reading">
      <view class="ux-card">
        <view class="ux-between">
          <text class="ux-section-title">交易记录</text>
          <button class="mini-button" :loading="refreshing" @click="refresh">刷新</button>
        </view>

        <view v-if="transactions.length === 0 && !refreshing" class="empty">暂无交易记录</view>

        <view v-for="item in transactions" :key="item.id" class="transaction-row">
          <view class="transaction-main">
            <text class="transaction-title">{{ item.title }}</text>
            <text class="transaction-desc">{{ formatTime(item.createdAt) }} · {{ transactionSourceText(item) }}</text>
            <text v-if="orderNoText(item)" class="transaction-order">订单 {{ orderNoText(item) }}</text>
          </view>
          <view class="transaction-amount">
            <text :class="item.amountCents >= 0 ? 'amount-plus' : 'amount-minus'">
              {{ item.amountCents >= 0 ? '+' : '-' }}¥{{ moneyText(Math.abs(item.amountCents)) }}
            </text>
            <text class="transaction-desc">余额 ¥{{ moneyText(item.balanceAfterCents) }}</text>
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
      <text v-else-if="transactions.length > 0" class="end-text">没有更多记录了</text>
    </view>
  </UxShell>
</template>

<script setup>
import { onMounted, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import { fetchTransactions } from '../../services/profileApi'

const PAGE_SIZE = 20
const transactions = ref([])
const hasMore = ref(false)
const refreshing = ref(false)
const loadingMore = ref(false)

onMounted(refresh)

async function refresh() {
  refreshing.value = true
  try {
    const data = await fetchTransactions({ limit: PAGE_SIZE, offset: 0 })
    transactions.value = data.items || []
    hasMore.value = Boolean(data.page?.hasMore)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    refreshing.value = false
  }
}

async function loadMore() {
  if (loadingMore.value || !hasMore.value) return

  loadingMore.value = true
  try {
    const data = await fetchTransactions({
      limit: PAGE_SIZE,
      offset: transactions.value.length
    })
    transactions.value = transactions.value.concat(data.items || [])
    hasMore.value = Boolean(data.page?.hasMore)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loadingMore.value = false
  }
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

function typeText(type) {
  const map = {
    recharge: '充值',
    deduct: '扣费',
    adjust: '调整'
  }
  return map[type] || '交易'
}

function transactionSourceText(item) {
  return item.source?.text || item.remark || typeText(item.type)
}

function orderNoText(item) {
  return item.orderNo || item.source?.orderNo || ''
}

function formatTime(value) {
  if (!value) return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}
</script>

<style>
.mini-button {
  width: 112rpx;
  height: 62rpx;
  margin: 0;
  border-radius: 16rpx;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
  font-size: 24rpx;
  font-weight: 800;
}

.transaction-row {
  min-height: 96rpx;
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 18rpx;
  padding: 18rpx 0;
  border-top: 1rpx solid #edf1f5;
}

.transaction-row:first-of-type {
  border-top: 0;
}

.transaction-main {
  flex: 1;
  min-width: 0;
}

.transaction-title {
  display: block;
  color: #172033;
  font-size: 27rpx;
  font-weight: 800;
}

.transaction-desc,
.empty,
.end-text {
  color: #697586;
  font-size: 22rpx;
}

.transaction-desc {
  display: block;
  margin-top: 6rpx;
  line-height: 1.35;
  word-break: break-all;
}

.transaction-order {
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

.empty {
  padding: 18rpx 0 4rpx;
  font-size: 25rpx;
}

.transaction-amount {
  flex-shrink: 0;
  text-align: right;
}

.amount-plus,
.amount-minus {
  display: block;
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
  border-radius: 16rpx;
  border: 1rpx solid #cbd5e1;
  background: #ffffff;
  color: #334155;
  font-size: 28rpx;
}

.end-text {
  display: block;
  padding: 12rpx 0 4rpx;
  text-align: center;
}
</style>
