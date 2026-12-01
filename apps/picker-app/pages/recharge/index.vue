<template>
  <UxShell title="账户充值" show-back>
    <view class="ux-content">
      <view class="ux-split-layout">
        <view class="ux-split-panel">
          <view class="recharge-balance">
            <view>
              <text class="balance-label">账户余额</text>
              <text class="balance">¥{{ moneyText(balanceCents) }}</text>
            </view>
            <view class="safe-row">
              <UxIcon name="check" :size="26" />
              <text>账户安全</text>
            </view>
          </view>

          <view class="section-block">
            <text class="section-heading">选择充值金额</text>
            <view class="amount-grid">
              <button
                v-for="item in quickAmounts"
                :key="item.amount"
                class="amount-card"
                :class="{ active: selectedAmount === item.amount }"
                @click="selectAmount(item.amount)"
              >
                <text class="amount-value">¥{{ item.amount }}</text>
                <text v-if="item.bonus" class="bonus-text">赠送 ¥{{ item.bonus }}</text>
                <text class="total-text">共 ¥{{ item.amount + item.bonus }}.00</text>
              </button>
            </view>

            <view class="custom-row">
              <text class="currency">¥</text>
              <input
                v-model="amountYuan"
                class="amount-input"
                type="digit"
                placeholder="自定义金额"
                confirm-type="done"
                @input="normalizeInput"
              />
            </view>
          </view>
        </view>
        <view class="ux-split-panel">
          <view class="ux-card">
            <text class="ux-section-title">选择支付方式</text>
            <view
              v-for="item in paymentMethods"
              :key="item.value"
              class="payment-row"
              :class="{ active: paymentMethod === item.value }"
              @click="paymentMethod = item.value"
            >
              <view class="radio-dot">
                <view v-if="paymentMethod === item.value" class="radio-inner"></view>
              </view>
              <view class="payment-icon">
                <UxIcon :name="item.icon" :size="32" />
              </view>
              <view class="payment-main">
                <text class="payment-title">{{ item.label }}</text>
                <text class="payment-desc">{{ item.desc }}</text>
              </view>
            </view>
          </view>

          <button class="ux-action-button" :loading="submitting" @click="handleSubmit">
            <UxIcon name="wallet" :size="30" />
            <text>确认充值</text>
          </button>

          <view class="notice-card">
            <view class="notice-icon">
              <UxIcon name="info" :size="30" />
            </view>
            <view class="notice-main">
              <text class="notice-title">充值说明</text>
              <text class="notice-line">充值金额将用于小车租赁费用、日常扣费和押金</text>
              <text class="notice-line">赠送金额与充值金额同时到账</text>
              <text class="notice-line">当前为模拟支付，后续可接入真实支付网关</text>
            </view>
          </view>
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
import { createRechargeOrder, fetchProfile } from '../../services/profileApi'

const quickAmounts = [
  { amount: 100, bonus: 5 },
  { amount: 300, bonus: 20 },
  { amount: 500, bonus: 40 },
  { amount: 1000, bonus: 100 }
]
const paymentMethods = [
  { value: 'wechat', label: '微信支付', icon: 'message', desc: '模拟微信支付立即到账' },
  { value: 'alipay', label: '支付宝', icon: 'card', desc: '模拟支付宝支付立即到账' },
  { value: 'bank', label: '银行卡', icon: 'wallet', desc: '模拟银行卡支付立即到账' }
]

const selectedAmount = ref(500)
const amountYuan = ref('500')
const paymentMethod = ref('wechat')
const balanceCents = ref(0)
const submitting = ref(false)
const amountCents = computed(() => yuanToCents(amountYuan.value))

onLoad((options) => {
  if (options.balanceCents !== undefined) {
    balanceCents.value = Number(options.balanceCents || 0)
  }
})

onShow(loadBalance)

async function loadBalance() {
  try {
    const profile = await fetchProfile()
    balanceCents.value = Number(profile?.balanceCents || 0)
  } catch (error) {
    uni.showToast({ title: error.message || '余额加载失败', icon: 'none' })
  }
}

function selectAmount(value) {
  selectedAmount.value = value
  amountYuan.value = String(value)
}

function normalizeInput(event) {
  const raw = String(event.detail?.value || '')
  amountYuan.value = raw
    .replace(/[^\d.]/g, '')
    .replace(/^(\d*\.?\d{0,2}).*$/, '$1')
    .replace(/^0+(\d)/, '$1')
  selectedAmount.value = Number(amountYuan.value)
}

async function handleSubmit() {
  if (!amountCents.value) {
    uni.showToast({ title: '请输入充值金额', icon: 'none' })
    return
  }

  submitting.value = true
  try {
    const result = await createRechargeOrder(amountCents.value, paymentMethod.value)
    goSuccess(result)
  } catch (error) {
    uni.showToast({ title: error.message || '充值暂不可用', icon: 'none' })
  } finally {
    submitting.value = false
  }
}

function goSuccess(result = {}) {
  const query = [
    `amountCents=${encodeURIComponent(result.creditCents || amountCents.value)}`,
    `payAmountCents=${encodeURIComponent(result.amountCents || amountCents.value)}`,
    `bonusCents=${encodeURIComponent(result.bonusCents || 0)}`,
    `paymentMethod=${encodeURIComponent(result.paymentMethod || paymentMethod.value)}`,
    `paymentMethodText=${encodeURIComponent(result.paymentMethodText || paymentText(paymentMethod.value))}`,
    `orderNo=${encodeURIComponent(result.orderNo || '')}`,
    `mockOrderNo=${encodeURIComponent(result.mockOrderNo || '')}`
  ]
  uni.navigateTo({ url: `/pages/recharge/success?${query.join('&')}` })
}

function paymentText(value) {
  return paymentMethods.find((item) => item.value === value)?.label || '模拟支付'
}

function yuanToCents(value) {
  const amount = Number(value)
  if (!Number.isFinite(amount) || amount <= 0) return 0
  return Math.round(amount * 100)
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}
</script>

<style>
.recharge-balance {
  margin-bottom: 28rpx;
  padding: 36rpx 32rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: 20rpx;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
  box-shadow: 0 18rpx 36rpx rgba(20, 184, 166, 0.24);
}

.balance-label {
  display: block;
  margin-bottom: 8rpx;
  color: rgba(255, 255, 255, 0.9);
  font-size: 26rpx;
}

.balance {
  display: block;
  font-size: 64rpx;
  font-weight: 900;
  line-height: 1.12;
}

.safe-row {
  display: flex;
  align-items: center;
  gap: 8rpx;
  color: rgba(255, 255, 255, 0.82);
  font-size: 23rpx;
  font-weight: 800;
}

.section-block {
  margin-bottom: 28rpx;
}

.section-heading {
  display: block;
  margin-bottom: 18rpx;
  color: #172033;
  font-size: 30rpx;
  font-weight: 900;
}

.amount-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18rpx;
}

.amount-card {
  min-height: 156rpx;
  margin: 0;
  padding: 22rpx 14rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  background: #ffffff;
  color: #172033;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.amount-card.active {
  border-color: #0f8f99;
  background: #ecfeff;
}

.amount-value,
.bonus-text,
.total-text {
  display: block;
  text-align: center;
}

.amount-value {
  color: #0f8f99;
  font-size: 42rpx;
  font-weight: 900;
  line-height: 1.1;
}

.bonus-text {
  margin-top: 12rpx;
  color: #16a34a;
  font-size: 23rpx;
  font-weight: 800;
}

.total-text {
  margin-top: 6rpx;
  color: #697586;
  font-size: 22rpx;
}

.custom-row {
  height: 92rpx;
  margin-top: 20rpx;
  padding: 0 22rpx;
  display: flex;
  align-items: center;
  gap: 12rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  background: #ffffff;
  box-sizing: border-box;
}

.currency {
  color: #0f8f99;
  font-size: 34rpx;
  font-weight: 900;
}

.amount-input {
  flex: 1;
  height: 90rpx;
  font-size: 32rpx;
  font-weight: 800;
}

.payment-row {
  min-height: 92rpx;
  padding: 18rpx;
  margin-top: 16rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  gap: 16rpx;
  background: #ffffff;
}

.payment-row.active {
  border-color: #0f8f99;
  background: #f0fdfa;
}

.radio-dot {
  width: 34rpx;
  height: 34rpx;
  border: 3rpx solid #0f8f99;
  border-radius: 50%;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
}

.radio-inner {
  width: 16rpx;
  height: 16rpx;
  border-radius: 50%;
  background: #0f8f99;
}

.payment-icon {
  width: 54rpx;
  height: 54rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  background: #ecfeff;
  color: #0f8f99;
}

.payment-main {
  flex: 1;
  min-width: 0;
}

.payment-title {
  display: block;
  color: #172033;
  font-size: 27rpx;
  font-weight: 900;
}

.payment-desc {
  display: block;
  margin-top: 6rpx;
  color: #697586;
  font-size: 22rpx;
}

.notice-card {
  margin-top: 24rpx;
  padding: 22rpx;
  border: 1rpx solid #bfdbfe;
  border-radius: 16rpx;
  display: flex;
  gap: 16rpx;
  background: #eff6ff;
}

.notice-icon {
  color: #2563eb;
  flex-shrink: 0;
}

.notice-main {
  flex: 1;
  min-width: 0;
}

.notice-title {
  display: block;
  margin-bottom: 8rpx;
  color: #1e40af;
  font-size: 25rpx;
  font-weight: 900;
}

.notice-line {
  display: block;
  margin-top: 5rpx;
  color: #1e40af;
  font-size: 22rpx;
  line-height: 1.45;
}
</style>
