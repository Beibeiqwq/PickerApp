<template>
  <UxShell title="流水明细" active-tab="profile" show-back>
    <view class="ux-content">
      <view class="ux-split-layout">
        <view class="ux-split-panel">
          <view class="search-card">
            <input
              v-model="keyword"
              class="search-input"
              confirm-type="search"
              placeholder="查询订单号、用户、车辆或标题"
              @confirm="handleSearch"
            />
            <view class="search-actions">
              <button class="mini-button" :loading="refreshing" @click="handleSearch">查询</button>
              <button class="ghost-button" @click="resetSearch">重置</button>
            </view>
          </view>
        </view>
        <view class="ux-split-panel">
          <view class="ux-card">
            <view class="ux-between">
              <text class="ux-section-title">账户流水</text>
              <button class="mini-button" :loading="refreshing" @click="refresh">刷新</button>
            </view>

            <view v-if="transactions.length === 0 && !refreshing" class="empty">暂无流水记录</view>

            <view v-for="item in transactions" :key="item.id" class="transaction-row">
              <view class="transaction-main">
                <text class="transaction-title">{{ item.title || typeText(item.type) }}</text>
                <text class="transaction-desc">{{ item.displayName || item.username || '-' }} · {{ item.username || '-' }}</text>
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
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { onMounted, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import { fetchAdminTransactions } from '../../services/adminApi'

const PAGE_SIZE = 20
const transactions = ref([])
const hasMore = ref(false)
const refreshing = ref(false)
const loadingMore = ref(false)
const keyword = ref('')

onMounted(refresh)

async function refresh() {
  refreshing.value = true
  try {
    const data = await fetchAdminTransactions({ limit: PAGE_SIZE, offset: 0, q: keyword.value })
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
    const data = await fetchAdminTransactions({
      limit: PAGE_SIZE,
      offset: transactions.value.length,
      q: keyword.value
    })
    transactions.value = transactions.value.concat(data.items || [])
    hasMore.value = Boolean(data.page?.hasMore)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loadingMore.value = false
  }
}

async function handleSearch() {
  await refresh()
}

async function resetSearch() {
  keyword.value = ''
  await refresh()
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

.search-card {
  margin-bottom: 22rpx;
  padding: 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
}

.search-input {
  height: 82rpx;
  margin-bottom: 16rpx;
  padding: 0 20rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  background: #f8fafc;
  color: #172033;
  font-size: 27rpx;
  box-sizing: border-box;
}

.search-actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 16rpx;
}

.search-actions .mini-button,
.ghost-button {
  width: 100%;
  height: 64rpx;
  margin: 0;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 25rpx;
  font-weight: 800;
  line-height: 1;
  box-sizing: border-box;
}

.ghost-button {
  border: 1rpx solid #cbd5e1;
  background: #ffffff;
  color: #334155;
}

.transaction-row {
  min-height: 108rpx;
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 18rpx;
  padding: 20rpx 0;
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
  font-weight: 900;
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
