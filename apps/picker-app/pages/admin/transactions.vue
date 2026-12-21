<template>
  <UxShell :title="userId ? '用户流水' : '流水明细'" active-tab="profile" show-back>
    <view class="ux-content">
      <view :class="wideWeb ? 'finance-panel' : 'ux-split-layout'">
        <view :class="wideWeb ? 'finance-toolbar' : 'ux-split-panel'">
          <text v-if="wideWeb" class="finance-title">{{ heading }}</text>
          <view :class="wideWeb ? 'finance-search' : 'search-card'">
            <input
              v-model="keyword"
              :class="wideWeb ? 'finance-input' : 'search-input'"
              confirm-type="search"
              :placeholder="userId ? '查询订单号、车辆或标题' : '查询订单号、用户、车辆或标题'"
              @blur="keyword = $event.detail.value"
              @confirm="refresh($event.detail.value)"
            />
            <view :class="wideWeb ? 'finance-search' : 'search-actions'">
              <button
                :class="wideWeb ? 'finance-button primary' : 'mini-button'"
                :loading="refreshing"
                :disabled="locked"
                @click="refresh(keyword)"
              >查询</button>
              <button :class="wideWeb ? 'finance-button' : 'ghost-button'" :disabled="locked" @click="resetSearch">重置</button>
              <button v-if="wideWeb" class="finance-button" :disabled="locked" @click="refresh()">刷新</button>
              <button v-if="wideWeb" class="finance-button" :loading="backingUp" :disabled="locked" @click="backupTransactions">备份流水</button>
              <button v-if="wideWeb" class="finance-button danger" :loading="clearing" :disabled="locked" @click="confirmClear">清空流水</button>
            </view>
          </view>
        </view>

        <template v-if="wideWeb">
          <view class="finance-scroll">
            <view class="finance-table transactions-table" role="table" :aria-label="heading">
              <view class="finance-row finance-head" role="row">
                <text role="columnheader">交易事项</text>
                <text role="columnheader">用户</text>
                <text role="columnheader">订单号</text>
                <text class="finance-number" role="columnheader">交易金额</text>
                <text class="finance-number" role="columnheader">交易后余额</text>
                <text role="columnheader">发生时间</text>
              </view>
              <view v-for="item in transactions" :key="item.id" class="finance-row finance-record" role="row">
                <view role="cell">
                  <view class="transaction-kind">
                    <text class="finance-copy">{{ item.title || typeText(item.type) }}</text>
                    <text class="finance-badge" :class="typeTone[item.type]">{{ typeText(item.type) }}</text>
                  </view>
                  <text v-if="item.source?.text || item.remark" class="finance-caption">{{ transactionSourceText(item) }}</text>
                </view>
                <view role="cell">
                  <text>{{ item.displayName || item.username || '—' }}</text>
                  <text v-if="item.username && item.displayName && item.username !== item.displayName" class="finance-caption">{{ item.username }}</text>
                </view>
                <text class="transaction-order-number" role="cell">{{ orderNoText(item) || '—' }}</text>
                <text class="finance-number" :class="item.amountCents >= 0 ? 'finance-positive' : 'finance-negative'" role="cell">
                  {{ item.amountCents >= 0 ? '+' : '-' }}¥{{ adminMoney(Math.abs(item.amountCents)) }}
                </text>
                <text class="finance-number finance-copy" role="cell">¥{{ adminMoney(item.balanceAfterCents) }}</text>
                <text role="cell">{{ adminTime(item.createdAt) }}</text>
              </view>
            </view>
          </view>
          <view v-if="loadFailed" class="finance-state error" role="alert">账户流水加载失败，请重试</view>
          <view v-else-if="!transactions.length" class="finance-state">
            {{ refreshing ? '正在加载流水…' : emptyText }}
          </view>
          <view v-if="transactions.length" class="finance-footer">
            <text>已加载 {{ transactions.length }} 条</text>
            <button v-if="hasMore" class="finance-button" :loading="loadingMore" :disabled="locked" @click="loadMore">加载更多</button>
          </view>
        </template>

        <view v-else class="ux-split-panel">
          <view class="ux-card">
            <view class="ux-between transaction-heading">
              <text class="ux-section-title">{{ heading }}</text>
              <view class="transaction-heading-actions">
                <button class="mini-button" :loading="refreshing" :disabled="locked" @click="refresh()">刷新</button>
                <button class="mini-button secondary-mini-button" :loading="backingUp" :disabled="locked" @click="backupTransactions">备份</button>
                <button class="mini-button danger-mini-button" :loading="clearing" :disabled="locked" @click="confirmClear">清空</button>
              </view>
            </view>

            <view v-if="loadFailed" class="empty" role="alert">账户流水加载失败，请重试</view>
            <view v-else-if="transactions.length === 0" class="empty">
              {{ refreshing ? '正在加载流水…' : emptyText }}
            </view>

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

          <button v-if="hasMore" class="load-more-button" :loading="loadingMore" :disabled="locked" @click="loadMore">加载更多</button>
          <text v-else-if="transactions.length > 0" class="end-text">没有更多记录了</text>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, ref } from 'vue'
import { onLoad } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import {
  backupAdminTransactions,
  clearAdminTransactions,
  fetchAdminTransactions
} from '../../services/adminApi'
import { useViewport } from '../../stores/viewport'
import { adminMoney, adminTime } from '../../utils/adminDisplay'

const PAGE_SIZE = 20
const transactions = ref([])
const hasMore = ref(false)
const refreshing = ref(false)
const loadingMore = ref(false)
const loadFailed = ref(false)
const backingUp = ref(false)
const clearing = ref(false)
const userId = ref('')
const keyword = ref('')
const appliedKeyword = ref('')
const heading = computed(() => userId.value ? '该用户的账户流水' : '账户流水')
const emptyText = computed(() => userId.value ? '该用户暂无匹配的流水记录' : '暂无流水记录')
const locked = computed(() => refreshing.value || loadingMore.value || backingUp.value || clearing.value)
const { viewport, isSplitView } = useViewport()
const wideWeb = computed(() => viewport.isH5 && isSplitView.value)
const typeTone = { recharge: 'green', deduct: 'amber', adjust: 'blue' }

onLoad((options = {}) => {
  userId.value = options.userId || ''
  refresh()
})

async function refresh(query = appliedKeyword.value, force = false) {
  if (locked.value && !force) return
  refreshing.value = true
  loadFailed.value = false
  try {
    const data = await fetchAdminTransactions({ limit: PAGE_SIZE, offset: 0, q: query, userId: userId.value })
    transactions.value = data.items || []
    hasMore.value = Boolean(data.page?.hasMore)
    appliedKeyword.value = query
  } catch (error) {
    loadFailed.value = true
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    refreshing.value = false
  }
}

async function loadMore() {
  if (locked.value || !hasMore.value) return

  loadingMore.value = true
  loadFailed.value = false
  try {
    const data = await fetchAdminTransactions({
      limit: PAGE_SIZE,
      offset: transactions.value.length,
      q: appliedKeyword.value,
      userId: userId.value
    })
    transactions.value = transactions.value.concat(data.items || [])
    hasMore.value = Boolean(data.page?.hasMore)
  } catch (error) {
    loadFailed.value = true
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loadingMore.value = false
  }
}

async function resetSearch() {
  keyword.value = ''
  await refresh('')
}

async function backupTransactions() {
  if (locked.value) return
  backingUp.value = true
  try {
    const result = await backupAdminTransactions(userId.value)
    uni.showToast({ title: `已备份 ${result.backup?.recordCount || 0} 条流水`, icon: 'success' })
  } catch (error) {
    uni.showToast({ title: error.message || '备份失败', icon: 'none' })
  } finally {
    backingUp.value = false
  }
}

function confirmClear() {
  if (locked.value) return
  uni.showModal({
    title: '确认清空流水',
    content: userId.value
      ? '清空该用户的全部流水记录，系统会先自动备份，操作完成后无法恢复。'
      : '清空当前客户的全部流水记录，系统会先自动备份，操作完成后无法恢复。',
    confirmText: '备份并清空',
    confirmColor: '#b42318',
    success: ({ confirm }) => {
      if (confirm) clearTransactions()
    }
  })
}

async function clearTransactions() {
  clearing.value = true
  try {
    const result = await clearAdminTransactions(userId.value)
    uni.showToast({
      title: `已清空 ${result.deletedCount || 0} 条，自动备份完成`,
      icon: 'success'
    })
    await refresh(appliedKeyword.value, true)
  } catch (error) {
    uni.showToast({ title: error.message || '清空失败', icon: 'none' })
  } finally {
    clearing.value = false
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

<style scoped src="../../styles/admin-finance.css"></style>

<style scoped>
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

.transaction-heading {
  margin-bottom: 16rpx;
}

.transaction-heading-actions {
  display: flex;
  align-items: center;
  gap: 10rpx;
}

.transaction-heading .ux-section-title {
  margin: 0;
}

.secondary-mini-button {
  border: 1rpx solid #cbd5e1;
  background: #ffffff;
  color: #334155;
}

.danger-mini-button {
  background: #fff1f2;
  color: #b42318;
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
  overflow-wrap: anywhere;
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
  display: inline-block;
  box-sizing: border-box;
  max-width: 100%;
  margin-top: 8rpx;
  padding: 6rpx 12rpx;
  border-radius: 12rpx;
  background: #f1f5f9;
  color: #334155;
  font-size: 21rpx;
  font-weight: 800;
  line-height: 1.4;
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

.transactions-table {
  --finance-table-width: 732px;
  --finance-columns: minmax(144px, 1.55fr) minmax(86px, 0.9fr) minmax(112px, 1.1fr) minmax(82px, 0.8fr) minmax(84px, 0.85fr) minmax(125px, 1.15fr);
}

.transaction-kind {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 5px 8px;
}

.transaction-order-number {
  color: #52647a;
  font-size: 12px;
  font-variant-numeric: tabular-nums;
}
</style>
