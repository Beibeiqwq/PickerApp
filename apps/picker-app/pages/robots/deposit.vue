<template>
  <UxShell title="押金信息" active-tab="profile" show-back>
    <view class="ux-content ux-deposit-content">
      <view v-if="loading" class="ux-deposit-empty">正在加载后端数据...</view>
      <view v-else-if="deposits.length === 0" class="ux-deposit-empty">暂无押金记录</view>

      <template v-else>
        <view class="ux-grid-two">
          <view v-for="item in deposits" :key="item.vehicleId" class="ux-deposit-section">
            <view class="ux-deposit-card ux-deposit-card-main">
              <view class="ux-deposit-head">
                <view class="ux-deposit-name">
                  <text class="ux-deposit-title">{{ item.vehicleName || '小车' }}</text>
                  <text class="ux-deposit-subtitle">{{ item.vehicleSn || '—' }}</text>
                </view>
                <view class="ux-deposit-status" :class="statusClass(item.status)">
                  <UxIcon :name="statusIcon(item.status)" :size="26" />
                  <text>{{ statusText(item.status) }}</text>
                </view>
              </view>

              <view class="ux-deposit-amount">
                <text class="ux-deposit-amount-label">押金金额</text>
                <text class="ux-deposit-amount-value">¥{{ moneyText(item.amountCents) }}</text>
              </view>

              <view class="ux-deposit-summary">
                <view class="ux-deposit-summary-box">
                  <text class="ux-deposit-summary-label">押金类型</text>
                  <text class="ux-deposit-summary-value">一次性</text>
                </view>
                <view class="ux-deposit-summary-box">
                  <text class="ux-deposit-summary-label">支付日期</text>
                  <text class="ux-deposit-summary-value">{{ formatDate(item.paidAt) }}</text>
                </view>
              </view>
            </view>

            <view class="ux-deposit-card ux-deposit-card-padded">
              <text class="ux-deposit-section-title">押金流程</text>
              <view class="ux-deposit-timeline">
                <view v-for="(step, index) in depositSteps(item)" :key="step.title" class="ux-deposit-timeline-row">
                  <view class="ux-deposit-timeline-mark">
                    <view class="ux-deposit-timeline-dot" :class="{ active: step.active }">
                      <UxIcon :name="step.icon" :size="28" />
                    </view>
                    <view
                      v-if="index < depositSteps(item).length - 1"
                      class="ux-deposit-timeline-line"
                      :class="{ active: step.active }"
                    ></view>
                  </view>
                  <view class="ux-deposit-timeline-body">
                    <text class="ux-deposit-timeline-title" :class="{ muted: !step.active }">{{ step.title }}</text>
                    <text class="ux-deposit-timeline-desc">{{ step.desc }}</text>
                  </view>
                </view>
              </view>
            </view>

            <view class="ux-deposit-card ux-deposit-card-padded">
              <text class="ux-deposit-section-title">押金详情</text>
              <view class="ux-deposit-detail-row">
                <text class="ux-deposit-detail-label">押金金额</text>
                <text class="ux-deposit-detail-value primary">¥{{ moneyText(item.amountCents) }}</text>
              </view>
              <view class="ux-deposit-detail-row">
                <text class="ux-deposit-detail-label">已缴金额</text>
                <text class="ux-deposit-detail-value">¥{{ moneyText(item.paidCents) }}</text>
              </view>
              <view class="ux-deposit-detail-row">
                <text class="ux-deposit-detail-label">待缴金额</text>
                <text class="ux-deposit-detail-value" :class="{ danger: canPay(item) }">¥{{ moneyText(pendingCents(item)) }}</text>
              </view>
              <view class="ux-deposit-detail-row">
                <text class="ux-deposit-detail-label">押金类型</text>
                <text class="ux-deposit-type-badge">一次性</text>
              </view>
              <view class="ux-deposit-detail-row">
                <text class="ux-deposit-detail-label">支付日期</text>
                <text class="ux-deposit-detail-value">{{ formatTime(item.paidAt) }}</text>
              </view>
              <view class="ux-deposit-detail-row last">
                <text class="ux-deposit-detail-label">当前状态</text>
                <view class="ux-deposit-mini-status" :class="statusClass(item.status)">
                  <UxIcon :name="statusIcon(item.status)" :size="22" />
                  <text>{{ statusText(item.status) }}</text>
                </view>
              </view>
            </view>

            <view class="ux-deposit-notice">
              <UxIcon name="info" :size="34" />
              <view class="ux-deposit-notice-body">
                <text class="ux-deposit-notice-title">押金说明</text>
                <text class="ux-deposit-notice-text">{{ depositNotice(item) }}</text>
              </view>
            </view>

            <view class="ux-deposit-actions">
              <button
                v-if="canPay(item)"
                class="ux-deposit-button ux-deposit-button-primary"
                :loading="payingVehicleId === item.vehicleId"
                @click="handlePay(item)"
              >
                <text class="ux-deposit-button-text">立即缴纳押金</text>
              </button>
              <button
                v-else-if="refundPending(item)"
                class="ux-deposit-button ux-deposit-button-disabled"
                disabled
              >
                <UxIcon name="clock" :size="28" />
                <text class="ux-deposit-button-text">等待管理员审核</text>
              </button>
              <button
                v-else-if="canRequestRefund(item)"
                class="ux-deposit-button ux-deposit-button-primary"
                :loading="requestingVehicleId === item.vehicleId"
                @click="handleRefund(item)"
              >
                <UxIcon name="wallet" :size="28" />
                <text class="ux-deposit-button-text">退还押金</text>
              </button>
              <button
                v-else-if="item.status !== 'refunded' && features?.simulatedRecharge"
                class="ux-deposit-button ux-deposit-button-primary"
                @click="goRecharge"
              >
                <text class="ux-deposit-button-text">充值账户</text>
              </button>
              <button class="ux-deposit-button ux-deposit-button-ghost" @click="showRefundPolicy">
                <UxIcon name="note" :size="28" />
                <text class="ux-deposit-button-text">查看退还政策</text>
              </button>
            </view>

            <text class="ux-deposit-support">如有疑问，请联系客服支持</text>
          </view>
        </view>

      </template>
    </view>
  </UxShell>
</template>

<script setup>
import { useCustomerFeatures } from '../../stores/features'
import { onMounted, ref } from 'vue'
import { onLoad } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute } from '../../data/uxbox'
import {
  fetchDeposits,
  payVehicleDeposit,
  requestVehicleDepositRefund
} from '../../services/businessApi'

const { features } = useCustomerFeatures()
const vehicleId = ref('')
const deposits = ref([])
const loading = ref(false)
const payingVehicleId = ref('')
const requestingVehicleId = ref('')

onLoad((options) => {
  vehicleId.value = options.vehicleId || options.id || ''
})

onMounted(loadDeposits)

async function loadDeposits() {
  loading.value = true
  try {
    deposits.value = await fetchDeposits(vehicleId.value)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function statusText(status) {
  const map = {
    unpaid: '未缴',
    paid: '已支付',
    refunded: '已退',
    waived: '无需押金'
  }
  return map[status] || '未知'
}

function statusClass(status) {
  if (status === 'paid') return 'paid'
  if (status === 'unpaid') return 'unpaid'
  if (status === 'refunded') return 'refunded'
  if (status === 'waived') return 'waived'
  return 'unknown'
}

function statusIcon(status) {
  if (status === 'paid' || status === 'refunded' || status === 'waived') return 'check'
  if (status === 'unpaid') return 'clock'
  return 'info'
}

function pendingCents(item) {
  return Math.max(0, Number(item.amountCents || 0) - Number(item.paidCents || 0))
}

function canPay(item) {
  return item.status === 'unpaid' && pendingCents(item) > 0
}

function refundPending(item) {
  return item.refundRequest?.status === 'pending'
}

function canRequestRefund(item) {
  return item.status === 'paid' && Number(item.paidCents || 0) > 0 && !refundPending(item)
}

function depositSteps(item) {
  const paid = item.status === 'paid' || item.status === 'refunded'
  const refunded = item.status === 'refunded'
  const requested = refundPending(item) || refunded
  const waived = item.status === 'waived'
  return [
    {
      title: waived ? '无需押金' : '支付押金',
      desc: waived ? '该小车无需缴纳押金' : (paid ? '押金已支付' : '等待缴纳押金'),
      icon: waived ? 'check' : 'card',
      active: paid || waived
    },
    {
      title: '生效中',
      desc: paid ? '押金保持冻结' : '缴纳后开始生效',
      icon: 'check',
      active: paid
    },
    {
      title: '退还申请',
      desc: refunded
        ? '退还申请已通过'
        : (requested ? '已发起押金退还请求，等待管理员审核' : '尚未发起退还申请'),
      icon: 'clock',
      active: requested
    },
    {
      title: '已退还',
      desc: refunded ? '押金已返还' : '押金退还后完成',
      icon: 'check',
      active: refunded
    }
  ]
}

function depositNotice(item) {
  if (item.status === 'waived') return '该小车当前配置为无需押金，可直接按租赁规则使用。'
  if (canPay(item)) return '押金未缴纳前，小车将不可使用；缴纳成功后才会开始后续扣费。'
  if (refundPending(item)) return '已发起押金退还请求，等待管理员审核。'
  if (item.status === 'refunded') return '押金已退回账户余额，本次押金流程已完成。'
  return item.remark || '一次性押金在租赁期间保持冻结状态，租赁结束后按照退还政策进行处理。'
}

function handlePay(item) {
  uni.showModal({
    title: '缴纳押金',
    content: `将从账户余额扣除 ¥${moneyText(pendingCents(item))}，用于 ${item.vehicleName || '小车'} 的押金。`,
    confirmText: '缴纳',
    confirmColor: '#0f8f99',
    success: async (res) => {
      if (!res.confirm) return

      payingVehicleId.value = item.vehicleId
      try {
        await payVehicleDeposit(item.vehicleId)
        uni.showToast({ title: '押金已缴纳', icon: 'success' })
        await loadDeposits()
      } catch (error) {
        uni.showToast({ title: error.message || '缴纳失败', icon: 'none' })
      } finally {
        payingVehicleId.value = ''
      }
    }
  })
}

function handleRefund(item) {
  uni.showModal({
    title: '申请退还押金',
    content: `确认申请退还 ${item.vehicleName || '小车'} 的押金 ¥${moneyText(item.paidCents)}？提交后将等待管理员审核。`,
    confirmText: '提交申请',
    confirmColor: '#0f8f99',
    success: async (res) => {
      if (!res.confirm) return

      requestingVehicleId.value = item.vehicleId
      try {
        await requestVehicleDepositRefund(item.vehicleId)
        uni.showToast({ title: '已发起退还申请', icon: 'success' })
        await loadDeposits()
      } catch (error) {
        uni.showToast({ title: error.message || '申请失败', icon: 'none' })
      } finally {
        requestingVehicleId.value = ''
      }
    }
  })
}

function goRecharge() {
  uni.navigateTo({ url: getUxRoute('top_up_account') })
}

function showRefundPolicy() {
  uni.showModal({
    title: '退还政策',
    content: '押金在租赁结束并完成设备检查后退还；如存在未结清费用或设备损坏，将按实际规则处理。',
    showCancel: false,
    confirmText: '知道了',
    confirmColor: '#0f8f99'
  })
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

function formatDate(value) {
  if (!value) return '-'
  const text = String(value)
  const match = text.match(/^(\d{4})-(\d{2})-(\d{2})/)
  if (match) return `${match[1]}-${match[2]}-${match[3]}`
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`
}
</script>

<style scoped>
.ux-deposit-content {
  width: 100%;
  margin: 0 auto;
  box-sizing: border-box;
}

.ux-deposit-section {
  display: flex;
  flex-direction: column;
  padding: 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #fff;
  box-sizing: border-box;
}

.ux-deposit-section .ux-deposit-card {
  border-radius: 12rpx;
  box-shadow: none;
}

.ux-deposit-section .ux-deposit-card-main {
  border-color: #cbe7e9;
  background: #f2fafb;
}

.ux-deposit-card,
.ux-deposit-empty,
.ux-deposit-notice {
  width: 100%;
  margin-bottom: 22rpx;
  border-radius: 24rpx;
  box-sizing: border-box;
  overflow: hidden;
}

.ux-deposit-card,
.ux-deposit-empty {
  border: 1rpx solid #e2e8f0;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.ux-deposit-card-main,
.ux-deposit-card-padded,
.ux-deposit-empty {
  padding: 26rpx;
}

.ux-deposit-empty {
  color: #697586;
  font-size: 26rpx;
  text-align: center;
}

.ux-deposit-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 16rpx;
  margin-bottom: 22rpx;
}

.ux-deposit-name {
  flex: 1;
  min-width: 0;
}

.ux-deposit-title,
.ux-deposit-subtitle,
.ux-deposit-amount-label,
.ux-deposit-amount-value,
.ux-deposit-summary-label,
.ux-deposit-summary-value,
.ux-deposit-section-title,
.ux-deposit-timeline-title,
.ux-deposit-timeline-desc,
.ux-deposit-notice-title,
.ux-deposit-notice-text,
.ux-deposit-support {
  display: block;
}

.ux-deposit-title {
  color: #172033;
  font-size: 31rpx;
  font-weight: 900;
  line-height: 1.25;
  word-break: break-all;
}

.ux-deposit-subtitle {
  margin-top: 8rpx;
  color: #697586;
  font-size: 23rpx;
  line-height: 1.35;
  word-break: break-all;
}

.ux-deposit-status,
.ux-deposit-mini-status {
  flex-shrink: 0;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6rpx;
  border: 1rpx solid transparent;
  border-radius: 999rpx;
  font-weight: 900;
  line-height: 1;
  white-space: nowrap;
  box-sizing: border-box;
}

.ux-deposit-status {
  min-width: 124rpx;
  height: 48rpx;
  padding: 0 16rpx;
  font-size: 23rpx;
}

.ux-deposit-mini-status {
  min-width: 108rpx;
  height: 42rpx;
  padding: 0 14rpx;
  font-size: 22rpx;
}

.ux-deposit-status.paid,
.ux-deposit-mini-status.paid,
.ux-deposit-status.refunded,
.ux-deposit-mini-status.refunded {
  border-color: #bbf7d0;
  background: #dcfce7;
  color: #15803d;
}

.ux-deposit-status.unpaid,
.ux-deposit-mini-status.unpaid {
  border-color: #fde68a;
  background: #fef3c7;
  color: #a16207;
}

.ux-deposit-status.waived,
.ux-deposit-mini-status.waived {
  border-color: #bae6fd;
  background: #e0f2fe;
  color: #0369a1;
}

.ux-deposit-status.unknown,
.ux-deposit-mini-status.unknown {
  border-color: #e2e8f0;
  background: #f1f5f9;
  color: #64748b;
}

.ux-deposit-amount {
  padding: 26rpx;
  border-radius: 22rpx;
  background: linear-gradient(135deg, rgba(6, 182, 212, 0.12), rgba(20, 184, 166, 0.12));
}

.ux-deposit-amount-label {
  color: #697586;
  font-size: 24rpx;
}

.ux-deposit-amount-value {
  margin-top: 8rpx;
  color: #0f8f99;
  font-size: 54rpx;
  font-weight: 900;
  line-height: 1.1;
}

.ux-deposit-summary {
  display: flex;
  gap: 18rpx;
  margin-top: 18rpx;
}

.ux-deposit-summary-box {
  flex: 1;
  min-width: 0;
  min-height: 104rpx;
  padding: 18rpx;
  border-radius: 20rpx;
  background: #f8fafc;
  box-sizing: border-box;
}

.ux-deposit-summary-label {
  color: #697586;
  font-size: 22rpx;
  line-height: 1.25;
}

.ux-deposit-summary-value {
  margin-top: 8rpx;
  color: #172033;
  font-size: 25rpx;
  font-weight: 900;
  line-height: 1.25;
  word-break: break-all;
}

.ux-deposit-section-title {
  margin-bottom: 22rpx;
  color: #172033;
  font-size: 30rpx;
  font-weight: 900;
  line-height: 1.25;
}

.ux-deposit-timeline-row {
  display: flex;
  gap: 22rpx;
}

.ux-deposit-timeline-mark {
  width: 72rpx;
  display: flex;
  flex-direction: column;
  align-items: center;
  flex-shrink: 0;
}

.ux-deposit-timeline-dot {
  width: 72rpx;
  height: 72rpx;
  border: 3rpx solid #e2e8f0;
  border-radius: 999rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #f8fafc;
  color: #94a3b8;
  box-sizing: border-box;
}

.ux-deposit-timeline-dot.active {
  border-color: #0f8f99;
  background: #0f8f99;
  color: #ffffff;
}

.ux-deposit-timeline-line {
  width: 4rpx;
  height: 72rpx;
  margin: 8rpx 0;
  border-radius: 999rpx;
  background: #e2e8f0;
}

.ux-deposit-timeline-line.active {
  background: #0f8f99;
}

.ux-deposit-timeline-body {
  flex: 1;
  min-width: 0;
  padding-bottom: 28rpx;
}

.ux-deposit-timeline-title {
  color: #172033;
  font-size: 26rpx;
  font-weight: 900;
  line-height: 1.25;
}

.ux-deposit-timeline-title.muted {
  color: #697586;
}

.ux-deposit-timeline-desc {
  margin-top: 8rpx;
  color: #697586;
  font-size: 23rpx;
  line-height: 1.4;
}

.ux-deposit-detail-row {
  min-height: 82rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 20rpx;
  border-bottom: 1rpx solid #edf1f5;
}

.ux-deposit-detail-row.last {
  border-bottom: 0;
}

.ux-deposit-detail-label {
  color: #697586;
  font-size: 25rpx;
  flex-shrink: 0;
}

.ux-deposit-detail-value {
  color: #172033;
  font-size: 25rpx;
  font-weight: 900;
  text-align: right;
  word-break: break-all;
}

.ux-deposit-detail-value.primary {
  color: #0f8f99;
  font-size: 30rpx;
}

.ux-deposit-detail-value.danger {
  color: #dc2626;
}

.ux-deposit-type-badge {
  padding: 7rpx 16rpx;
  border-radius: 999rpx;
  background: #f1f5f9;
  color: #475569;
  font-size: 22rpx;
  font-weight: 900;
  line-height: 1.2;
}

.ux-deposit-notice {
  padding: 24rpx;
  border: 1rpx solid #bfdbfe;
  display: flex;
  align-items: flex-start;
  gap: 16rpx;
  background: #eff6ff;
  color: #2563eb;
}

.ux-deposit-notice-body {
  flex: 1;
  min-width: 0;
}

.ux-deposit-notice-title {
  color: #1e3a8a;
  font-size: 25rpx;
  font-weight: 900;
  line-height: 1.25;
}

.ux-deposit-notice-text {
  margin-top: 8rpx;
  color: #1e40af;
  font-size: 23rpx;
  line-height: 1.45;
}

.ux-deposit-actions {
  display: flex;
  flex-direction: column;
  gap: 18rpx;
  margin-top: auto;
}

.ux-deposit-button {
  width: 100%;
  height: 88rpx;
  min-height: 88rpx;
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

.ux-deposit-button-primary {
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
}

.ux-deposit-button-disabled {
  border: 1rpx solid #cbd5e1;
  background: #f1f5f9;
  color: #64748b;
}

.ux-deposit-button-ghost {
  border: 1rpx solid #d7dee8;
  background: #ffffff;
  color: #172033;
}

.ux-deposit-button-text {
  line-height: 1;
}

.ux-deposit-support {
  padding: 16rpx 0 0;
  color: #94a3b8;
  font-size: 22rpx;
  line-height: 1.35;
  text-align: center;
}
</style>
