<template>
  <UxShell title="押金退还审核" active-tab="profile" show-back>
    <view class="ux-content refund-content">
      <view class="refund-filters">
        <view
          v-for="item in filters"
          :key="item.value || 'all'"
          class="refund-filter"
          :class="{ active: activeFilter === item.value }"
          @click="selectFilter(item.value)"
        >
          {{ item.label }}
        </view>
      </view>

      <view v-if="loading" class="refund-empty">正在加载审核记录...</view>
      <view v-else-if="requests.length === 0" class="refund-empty">暂无相关申请</view>

      <view class="ux-grid-two">
        <view
          v-for="item in requests"
          :key="item.id"
          class="refund-card"
          :class="{ highlighted: String(item.id) === requestId }"
        >
          <view class="refund-head">
            <view class="refund-title-wrap">
              <text class="refund-title">{{ item.vehicleName || item.vehicleId }}</text>
              <text class="refund-subtitle">{{ item.vehicleSn || item.vehicleId }}</text>
            </view>
            <text class="refund-status" :class="item.status">{{ statusText(item.status) }}</text>
          </view>

          <view class="refund-amount">
            <text class="refund-amount-label">申请退还</text>
            <text class="refund-amount-value">¥{{ moneyText(item.amountCents) }}</text>
          </view>

          <view class="refund-info-row">
            <text class="refund-info-label">申请用户</text>
            <text class="refund-info-value">{{ item.userName }} · {{ item.username || '-' }}</text>
          </view>
          <view class="refund-info-row">
            <text class="refund-info-label">申请时间</text>
            <text class="refund-info-value">{{ formatTime(item.requestedAt) }}</text>
          </view>
          <view v-if="item.status !== 'pending'" class="refund-info-row">
            <text class="refund-info-label">审核信息</text>
            <text class="refund-info-value">
              {{ item.reviewerName || '-' }} · {{ formatTime(item.reviewedAt) }}
            </text>
          </view>
          <view v-if="item.reviewRemark" class="refund-info-row">
            <text class="refund-info-label">审核备注</text>
            <text class="refund-info-value">{{ item.reviewRemark }}</text>
          </view>

          <view v-if="item.status === 'pending'" class="refund-actions">
            <button
              class="refund-button reject"
              :loading="reviewingKey === `${item.id}:rejected`"
              @click="review(item, 'rejected')"
            >
              <UxIcon name="circle-alert" :size="28" />
              <text>拒绝</text>
            </button>
            <button
              class="refund-button approve"
              :loading="reviewingKey === `${item.id}:approved`"
              @click="review(item, 'approved')"
            >
              <UxIcon name="check" :size="28" />
              <text>通过并退款</text>
            </button>
          </view>
        </view>
      </view>

    </view>
  </UxShell>
</template>

<script setup>
import { ref } from 'vue'
import { onLoad, onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import {
  fetchAdminDepositRefunds,
  reviewAdminDepositRefund
} from '../../services/adminApi'

const filters = [
  { label: '待审核', value: 'pending' },
  { label: '全部', value: '' },
  { label: '已通过', value: 'approved' },
  { label: '已拒绝', value: 'rejected' }
]
const activeFilter = ref('pending')
const requestId = ref('')
const requests = ref([])
const loading = ref(false)
const reviewingKey = ref('')

onLoad((options) => {
  requestId.value = String(options.requestId || '')
  if (requestId.value) activeFilter.value = ''
})

onShow(loadRequests)

async function loadRequests() {
  loading.value = true
  try {
    requests.value = await fetchAdminDepositRefunds(activeFilter.value, requestId.value)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function selectFilter(value) {
  if (activeFilter.value === value && !requestId.value) return
  requestId.value = ''
  activeFilter.value = value
  loadRequests()
}

function review(item, action) {
  const approving = action === 'approved'
  uni.showModal({
    title: approving ? '通过押金退还申请' : '拒绝押金退还申请',
    content: approving
      ? `确认向 ${item.userName} 的账户余额退还 ¥${moneyText(item.amountCents)}？`
      : `确认拒绝 ${item.userName} 提交的押金退还申请？`,
    confirmText: approving ? '通过并退款' : '拒绝',
    confirmColor: approving ? '#0f8f99' : '#dc2626',
    success: async (res) => {
      if (!res.confirm) return

      reviewingKey.value = `${item.id}:${action}`
      try {
        await reviewAdminDepositRefund(item.id, action)
        uni.showToast({ title: approving ? '押金已退还' : '申请已拒绝', icon: 'success' })
        await loadRequests()
      } catch (error) {
        uni.showToast({ title: error.message || '审核失败', icon: 'none' })
      } finally {
        reviewingKey.value = ''
      }
    }
  })
}

function statusText(status) {
  const map = {
    pending: '待审核',
    approved: '已通过',
    rejected: '已拒绝'
  }
  return map[status] || '未知'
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
.refund-content {
  width: 100%;
  margin: 0 auto;
  box-sizing: border-box;
}

.refund-filters {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 8rpx;
  margin-bottom: 22rpx;
  padding: 8rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #f1f5f9;
  box-sizing: border-box;
}

.refund-filter {
  min-width: 0;
  height: 62rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  border-radius: 12rpx;
  color: #64748b;
  font-size: 23rpx;
  font-weight: 800;
  white-space: nowrap;
}

.refund-filter.active {
  background: #ffffff;
  color: #0f8f99;
  box-shadow: 0 2rpx 8rpx rgba(15, 23, 42, 0.08);
}

.refund-card,
.refund-empty {
  margin-bottom: 22rpx;
  padding: 26rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
}

.refund-card.highlighted {
  border-color: #0f8f99;
  box-shadow: 0 0 0 2rpx rgba(15, 143, 153, 0.12);
}

.refund-empty {
  color: #697586;
  font-size: 26rpx;
  text-align: center;
}

.refund-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 18rpx;
}

.refund-title-wrap {
  flex: 1;
  min-width: 0;
}

.refund-title,
.refund-subtitle,
.refund-amount-label,
.refund-amount-value {
  display: block;
}

.refund-title {
  color: #172033;
  font-size: 30rpx;
  font-weight: 900;
  line-height: 1.3;
  word-break: break-all;
}

.refund-subtitle {
  margin-top: 6rpx;
  color: #697586;
  font-size: 22rpx;
  word-break: break-all;
}

.refund-status {
  flex-shrink: 0;
  padding: 9rpx 16rpx;
  border-radius: 999rpx;
  font-size: 22rpx;
  font-weight: 900;
  line-height: 1;
}

.refund-status.pending {
  background: #fef3c7;
  color: #a16207;
}

.refund-status.approved {
  background: #dcfce7;
  color: #15803d;
}

.refund-status.rejected {
  background: #fee2e2;
  color: #b91c1c;
}

.refund-amount {
  margin: 22rpx 0 12rpx;
  padding: 22rpx;
  border-radius: 16rpx;
  background: #ecfeff;
}

.refund-amount-label {
  color: #64748b;
  font-size: 23rpx;
}

.refund-amount-value {
  margin-top: 6rpx;
  color: #0f8f99;
  font-size: 42rpx;
  font-weight: 900;
}

.refund-info-row {
  min-height: 72rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
  border-bottom: 1rpx solid #edf1f5;
}

.refund-info-label {
  flex-shrink: 0;
  color: #697586;
  font-size: 23rpx;
}

.refund-info-value {
  min-width: 0;
  color: #334155;
  font-size: 23rpx;
  font-weight: 800;
  line-height: 1.4;
  text-align: right;
  word-break: break-all;
}

.refund-actions {
  display: grid;
  grid-template-columns: minmax(0, 0.8fr) minmax(0, 1.2fr);
  gap: 16rpx;
  margin-top: 22rpx;
}

.refund-button {
  width: 100%;
  height: 76rpx;
  margin: 0;
  padding: 0 16rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 8rpx;
  font-size: 25rpx;
  font-weight: 900;
  line-height: 1;
  box-sizing: border-box;
}

.refund-button.reject {
  border: 1rpx solid #fecaca;
  background: #ffffff;
  color: #dc2626;
}

.refund-button.approve {
  background: #0f8f99;
  color: #ffffff;
}
</style>
