<template>
  <UxShell title="充值历史" active-tab="profile" show-back>
    <view class="ux-content ux-content-reading">
      <view class="ux-card">
        <text class="ux-section-title">充值记录</text>
        <view v-if="loading" class="empty">正在加载后端数据...</view>
        <view v-else-if="rechargeItems.length === 0" class="empty">暂无充值记录</view>
        <view v-for="item in rechargeItems" :key="item.id" class="history-row">
          <view class="history-main">
            <text class="history-title">{{ item.title }}</text>
            <text class="history-time">{{ formatTime(item.createdAt) }}</text>
            <text v-if="item.orderNo" class="history-order">订单 {{ item.orderNo }}</text>
          </view>
          <text class="history-amount">+¥{{ moneyText(item.amountCents) }}</text>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, onMounted, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import { fetchTransactions } from '../../services/profileApi'

const transactions = ref([])
const loading = ref(false)
const rechargeItems = computed(() => transactions.value.filter((item) => {
  return item.type === 'recharge' || (Number(item.amountCents || 0) > 0 && item.type !== 'adjust')
}))

onMounted(loadTransactions)

async function loadTransactions() {
  loading.value = true
  try {
    const data = await fetchTransactions({ limit: 30, offset: 0 })
    transactions.value = data.items || []
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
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
.history-row {
  min-height: 92rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
  border-top: 1rpx solid #edf1f5;
}

.history-row:first-of-type {
  border-top: 0;
}

.history-main {
  flex: 1;
  min-width: 0;
  padding: 12rpx 0;
}

.history-title {
  display: block;
  color: #172033;
  font-size: 27rpx;
  font-weight: 800;
}

.history-time {
  display: block;
  margin-top: 6rpx;
  color: #697586;
  font-size: 22rpx;
}

.history-order {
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

.history-amount {
  flex-shrink: 0;
  color: #16a34a;
  font-size: 30rpx;
  font-weight: 900;
}

.empty {
  padding: 18rpx 0 4rpx;
  color: #98a2b3;
  font-size: 25rpx;
}
</style>
