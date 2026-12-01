<template>
  <UxGenericPage page-id="recharge_success_confirmation" :override="override" />
</template>

<script setup>
import { computed, ref } from 'vue'
import { onLoad } from '@dcloudio/uni-app'
import UxGenericPage from '../../components/uxbox/UxGenericPage.vue'

const amountCents = ref(0)
const payAmountCents = ref(0)
const bonusCents = ref(0)
const paymentMethodText = ref('')
const orderNo = ref('')
const mockOrderNo = ref('')

const override = computed(() => ({
  sections: [
    { type: 'result', title: '充值成功', value: `¥${moneyText(amountCents.value)}`, description: '余额已更新，可继续租赁小车。' },
    {
      type: 'info',
      title: '模拟支付信息',
      rows: [
        ['支付方式', paymentMethodText.value || '模拟支付'],
        ['实付金额', `¥${moneyText(payAmountCents.value || amountCents.value)}`],
        ['赠送金额', `¥${moneyText(bonusCents.value)}`],
        ['充值订单', orderNo.value || '-'],
        ['支付流水', mockOrderNo.value || '-']
      ]
    },
    {
      type: 'actions',
      items: [
        { label: '查看余额', pageId: 'account_balance', primary: true },
        { label: '充值历史', pageId: 'recharge_history' }
      ]
    }
  ]
}))

onLoad((options) => {
  amountCents.value = Number(options.amountCents || 0)
  payAmountCents.value = Number(options.payAmountCents || 0)
  bonusCents.value = Number(options.bonusCents || 0)
  paymentMethodText.value = decodeURIComponent(options.paymentMethodText || '')
  orderNo.value = decodeURIComponent(options.orderNo || '')
  mockOrderNo.value = decodeURIComponent(options.mockOrderNo || '')
})

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}
</script>
