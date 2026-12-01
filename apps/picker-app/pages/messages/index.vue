<template>
  <UxShell
    :title="pageTitle"
    active-tab="message"
    :show-back="Boolean(vehicleId)"
    :right-text="adminMode ? '发布' : ''"
    @rightClick="goPublish"
  >
    <view class="ux-content">
      <view v-if="loading" class="empty-card">正在加载后端数据...</view>
      <view v-else-if="messages.length === 0" class="empty-card">暂无消息</view>

      <view class="ux-grid-two">
        <view v-for="item in messages" :key="item.id" class="message-card" @click="openMessage(item)">
          <view class="message-mark" :class="item.level">
            <UxIcon :name="messageIcon(item)" :size="36" />
          </view>
          <view class="message-body">
            <view class="ux-between">
              <text class="ux-card-title">{{ item.title }}</text>
              <text class="message-time">{{ formatTime(item.createdAt) }}</text>
            </view>
            <text class="ux-card-desc">{{ item.content }}</text>
            <text v-if="item.vehicleName" class="message-source">{{ item.vehicleName }} {{ item.vehicleSn || '' }}</text>
            <text v-else-if="item.senderName" class="message-source">发布人：{{ item.senderName }}</text>
            <view class="message-footer">
              <text class="message-type">{{ typeText(item.type) }}</text>
              <button
                v-if="isDepositRefundMessage(item)"
                class="handle-button"
                @click.stop="openDepositRefundMessage(item)"
              >
                {{ adminMode && item.type === 'deposit_refund_request' ? '去审核' : '查看押金' }}
              </button>
              <button v-else-if="isFaultMessage(item)" class="handle-button" @click.stop="openFaultMessage(item)">
                去处理
              </button>
              <button
                v-else-if="hasAutomaticTarget(item)"
                class="handle-button"
                @click.stop="openAutomaticMessage(item)"
              >
                去查看
              </button>
            </view>
          </view>
          <text v-if="!item.read" class="unread-dot"></text>
        </view>
      </view>

    </view>
  </UxShell>
</template>

<script setup>
import { computed, ref } from 'vue'
import { onLoad, onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute } from '../../data/uxbox'
import { getCurrentUser } from '../../stores/session'
import { fetchMessages, markMessageRead } from '../../services/businessApi'

const messages = ref([])
const loading = ref(false)
const vehicleId = ref('')
const adminMode = computed(() => getCurrentUser()?.role === 'admin')
const pageTitle = computed(() => vehicleId.value ? '当前小车消息' : '小车消息中心')

onLoad((options) => {
  vehicleId.value = options.vehicleId || options.id || ''
})

onShow(loadMessages)

async function loadMessages() {
  loading.value = true
  try {
    messages.value = await fetchMessages(vehicleId.value)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

async function openMessage(item) {
  await ensureRead(item)
  if (isDepositRefundMessage(item)) return openDepositRefundMessage(item, false)
  if (isFaultMessage(item)) return openFaultMessage(item, false)
  if (hasAutomaticTarget(item)) return openAutomaticMessage(item, false)
  uni.showToast({ title: '消息已读', icon: 'none' })
}

async function openDepositRefundMessage(item, markRead = true) {
  if (markRead) await ensureRead(item)
  if (adminMode.value && item.type === 'deposit_refund_request') {
    const requestId = encodeURIComponent(item.eventKey || '')
    uni.navigateTo({ url: `${getUxRoute('admin_deposit_refunds')}?requestId=${requestId}` })
    return
  }
  const vehicleQuery = item.vehicleId
    ? `?vehicleId=${encodeURIComponent(item.vehicleId)}`
    : ''
  uni.navigateTo({ url: `${getUxRoute('picker_robot_deposit_info')}${vehicleQuery}` })
}

async function openFaultMessage(item, markRead = true) {
  if (markRead) await ensureRead(item)
  const query = item.faultId
    ? `?id=${encodeURIComponent(item.faultId)}`
    : `?vehicleId=${encodeURIComponent(item.vehicleId || '')}`
  uni.navigateTo({ url: `${getUxRoute('picker_robot_fault_details')}${query}` })
}

async function openAutomaticMessage(item, markRead = true) {
  if (markRead) await ensureRead(item)
  const vehicleQuery = item.vehicleId
    ? `?vehicleId=${encodeURIComponent(item.vehicleId)}`
    : ''
  if (['vehicle_online', 'vehicle_offline', 'battery_full', 'battery_low', 'battery_critical'].includes(item.eventType)) {
    uni.navigateTo({ url: `${getUxRoute('picker_robot_real_time_status')}${vehicleQuery}` })
    return
  }
  if (['balance_insufficient', 'billing_paid', 'overdue_settled'].includes(item.eventType)) {
    uni.navigateTo({ url: getUxRoute('account_balance') })
    return
  }
  if (['lease_renewal_reminder', 'lease_expired'].includes(item.eventType)) {
    uni.navigateTo({ url: `${getUxRoute('picker_robot_rental_status')}${vehicleQuery}` })
    return
  }
  if (['fault_processing', 'fault_resolved'].includes(item.eventType)) {
    openFaultMessage(item, false)
    return
  }
  if (['task_started', 'task_completed', 'task_failed'].includes(item.eventType)) {
    uni.navigateTo({ url: `${getUxRoute('picker_robot_real_time_status')}${vehicleQuery}` })
  }
}

async function ensureRead(item) {
  if (item.read) return
  try {
    await markMessageRead(item.id)
    item.read = true
  } catch {}
}

function isFaultMessage(item) {
  return ['vehicle_alert', 'support_request'].includes(item.type) && Boolean(item.faultId || item.vehicleId)
}

function isDepositRefundMessage(item) {
  return item.type === 'deposit_refund_request' || [
    'deposit_refund_requested',
    'deposit_refund_approved',
    'deposit_refund_rejected'
  ].includes(item.eventType)
}

function hasAutomaticTarget(item) {
  return item.type === 'automatic' && [
    'vehicle_online',
    'vehicle_offline',
    'battery_full',
    'battery_low',
    'battery_critical',
    'balance_insufficient',
    'billing_paid',
    'overdue_settled',
    'lease_renewal_reminder',
    'lease_expired',
    'fault_processing',
    'fault_resolved',
    'task_started',
    'task_completed',
    'task_failed'
  ].includes(item.eventType)
}

function typeText(type) {
  const map = {
    vehicle_alert: '车辆告警',
    announcement: '公告',
    support_request: '故障求助',
    deposit_refund_request: '押金审核',
    automatic: '自动提醒'
  }
  return map[type] || '消息'
}

function goPublish() {
  if (!adminMode.value) return
  uni.navigateTo({ url: getUxRoute('admin_announcements') })
}

function messageIcon(item) {
  if (isDepositRefundMessage(item)) return 'wallet'
  if (['battery_full', 'battery_low', 'battery_critical'].includes(item.eventType)) return 'battery'
  if (['balance_insufficient', 'billing_paid', 'overdue_settled'].includes(item.eventType)) return 'wallet'
  if (['lease_renewal_reminder', 'lease_expired'].includes(item.eventType)) return 'calendar'
  if (['vehicle_online', 'fault_processing'].includes(item.eventType)) return 'activity'
  if (['task_started', 'task_completed', 'task_failed'].includes(item.eventType)) return 'activity'
  if (['vehicle_offline', 'fault_resolved'].includes(item.eventType)) return item.eventType === 'fault_resolved' ? 'check' : 'circle-alert'
  if (item.level === 'danger') return 'alert'
  if (item.level === 'warn') return 'wallet'
  return 'check'
}

function formatTime(value) {
  if (!value) return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}
</script>

<style>
.message-card,
.empty-card {
  margin-bottom: 20rpx;
  padding: 24rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.message-card {
  position: relative;
  display: flex;
  gap: 18rpx;
}

.empty-card {
  color: #697586;
  font-size: 26rpx;
}

.message-mark {
  width: 72rpx;
  height: 72rpx;
  border-radius: 36rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  background: #ecfeff;
  color: #0f8f99;
}

.message-mark.warn {
  background: #fef3c7;
  color: #a16207;
}

.message-mark.danger {
  background: #fee2e2;
  color: #b91c1c;
}

.message-body {
  flex: 1;
  min-width: 0;
}

.message-time,
.message-source {
  flex-shrink: 0;
  color: #98a2b3;
  font-size: 22rpx;
}

.message-source {
  display: block;
  margin-top: 8rpx;
}

.message-footer {
  min-height: 56rpx;
  margin-top: 12rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 16rpx;
}

.message-type {
  color: #697586;
  font-size: 21rpx;
  font-weight: 800;
}

.handle-button {
  width: 132rpx;
  height: 56rpx;
  min-height: 56rpx;
  margin: 0;
  padding: 0;
  display: flex;
  align-items: center;
  justify-content: center;
  border: 1rpx solid #0f8f99;
  border-radius: 12rpx;
  background: #ffffff;
  color: #0f8f99;
  font-size: 23rpx;
  font-weight: 900;
  line-height: 1;
  box-sizing: border-box;
}

.unread-dot {
  position: absolute;
  top: 18rpx;
  right: 18rpx;
  width: 14rpx;
  height: 14rpx;
  border-radius: 50%;
  background: #ef4444;
}
</style>
