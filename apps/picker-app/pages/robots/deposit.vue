<template>
  <UxShell title="押金信息" active-tab="profile" show-back>
    <view class="ux-content ux-deposit-content">
      <view v-if="loading" class="ux-deposit-empty">正在加载后端数据...</view>
      <view v-else-if="loadError" class="ux-deposit-empty" role="alert">
        <text>{{ loadError }}</text>
        <button class="ux-action-button ghost retry-button" @click="loadDeposits">重试</button>
      </view>
      <view v-else-if="deposits.length === 0" class="ux-deposit-empty">暂无押金记录</view>

      <view v-else class="ux-grid-two">
        <VehicleDepositCard
          v-for="item in deposits"
          :key="item.vehicleId"
          :item="item"
          :paying="payingVehicleId === item.vehicleId"
          :requesting="requestingVehicleId === item.vehicleId"
          :can-recharge="Boolean(features?.simulatedRecharge)"
          @pay="handlePay(item, $event)"
          @refund="handleRefund(item)"
          @recharge="goRecharge"
        />
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { useCustomerFeatures } from '../../stores/features'
import { ref } from 'vue'
import { onLoad } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import VehicleDepositCard from '../../components/robots/VehicleDepositCard.vue'
import { getUxRoute } from '../../data/uxbox'
import {
  fetchDeposits,
  payVehicleDeposit,
  requestVehicleDepositRefund
} from '../../services/businessApi'
import { moneyText } from '../../utils/format'

const { features } = useCustomerFeatures()
const vehicleId = ref('')
const deposits = ref([])
const loading = ref(true)
const loadError = ref('')
const payingVehicleId = ref('')
const requestingVehicleId = ref('')

onLoad((options = {}) => {
  vehicleId.value = options.vehicleId || options.id || ''
  loadDeposits()
})

async function loadDeposits() {
  loading.value = true
  loadError.value = ''
  try {
    deposits.value = await fetchDeposits(vehicleId.value)
  } catch (error) {
    loadError.value = error.message || '押金加载失败'
  } finally {
    loading.value = false
  }
}

function handlePay(item, pendingCents) {
  uni.showModal({
    title: '缴纳押金',
    content: `将从账户余额扣除 ¥${moneyText(pendingCents)}，用于 ${item.vehicleName || '小车'} 的押金。`,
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
</script>

<style scoped>
.ux-deposit-content {
  width: 100%;
  margin: 0 auto;
  box-sizing: border-box;
}

.ux-deposit-empty {
  width: 100%;
  margin-bottom: 22rpx;
  padding: 26rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 24rpx;
  background: #ffffff;
  box-sizing: border-box;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  color: #697586;
  font-size: 26rpx;
  text-align: center;
}

.retry-button {
  width: auto;
  margin: 16rpx auto 0;
}
</style>
