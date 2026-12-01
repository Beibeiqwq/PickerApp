<template>
  <UxShell
    title="押金管理"
    active-tab="profile"
    show-back
    right-text="审核记录"
    @rightClick="goRefundHistory"
  >
    <view class="ux-content deposit-content">
      <view class="deposit-overview">
        <view v-for="item in overviewItems" :key="item.label" class="overview-item">
          <text class="overview-value" :class="item.tone">{{ item.value }}</text>
          <text class="overview-label">{{ item.label }}</text>
        </view>
      </view>

      <view class="search-panel">
        <input
          v-model="keyword"
          class="search-input"
          confirm-type="search"
          placeholder="查询车辆名称、SN 或用户"
          @confirm="loadDeposits"
        />
        <view class="search-actions">
          <button class="search-button primary" :loading="loading" @click="loadDeposits">
            <UxIcon name="search" :size="26" />
            <text>查询</text>
          </button>
          <button class="search-button ghost" @click="resetSearch">重置</button>
        </view>
      </view>

      <scroll-view class="filter-scroll" scroll-x :show-scrollbar="false">
        <view class="filter-row">
          <view
            v-for="item in filters"
            :key="item.value || 'all'"
            class="filter-item"
            :class="{ active: activeFilter === item.value }"
            @click="selectFilter(item.value)"
          >
            {{ item.label }}
          </view>
        </view>
      </scroll-view>

      <view v-if="loading && deposits.length === 0" class="empty-panel">正在加载押金数据...</view>
      <view v-else-if="deposits.length === 0" class="empty-panel">暂无相关押金记录</view>

      <view class="ux-grid-two">
        <view v-for="item in deposits" :key="item.vehicleId" class="deposit-card">
          <view class="deposit-head">
            <view class="vehicle-main">
              <text class="vehicle-name">{{ item.vehicleName || item.vehicleId }}</text>
              <text class="vehicle-sn">{{ item.vehicleSn || item.vehicleId }}</text>
            </view>
            <text class="deposit-status" :class="statusClass(item.status)">
              {{ statusText(item.status) }}
            </text>
          </view>

          <view class="deposit-user">
            <UxIcon name="user" :size="28" />
            <text>{{ item.userName ? `${item.userName} · ${item.username || '-'}` : '暂未绑定用户' }}</text>
          </view>

          <view class="amount-grid">
            <view class="amount-item">
              <text class="amount-label">应缴押金</text>
              <text class="amount-value">¥{{ moneyText(item.amountCents) }}</text>
            </view>
            <view class="amount-item">
              <text class="amount-label">已缴押金</text>
              <text class="amount-value paid">¥{{ moneyText(item.paidCents) }}</text>
            </view>
          </view>

          <view v-if="item.refundRequest" class="refund-notice">
            <view class="refund-notice-main">
              <UxIcon name="clock" :size="30" />
              <view>
                <text class="refund-notice-title">押金退还待审核</text>
                <text class="refund-notice-desc">
                  ¥{{ moneyText(item.refundRequest.amountCents) }} · {{ formatTime(item.refundRequest.requestedAt) }}
                </text>
              </view>
            </view>
            <button class="review-button" @click="goReview(item)">
              <text>去审核</text>
              <UxIcon name="chevron-right" :size="24" />
            </button>
          </view>

          <view class="deposit-editor">
            <text class="editor-title">押金设置</text>
            <view class="editor-field">
              <text class="editor-label">金额（元）</text>
              <input
                v-model="depositForm[item.vehicleId].amountYuan"
                class="editor-input"
                type="digit"
                :disabled="amountLocked(item)"
                placeholder="0 表示无需押金"
              />
            </view>
            <view class="editor-field">
              <text class="editor-label">备注</text>
              <input
                v-model="depositForm[item.vehicleId].remark"
                class="editor-input"
                :disabled="Boolean(item.refundRequest)"
                placeholder="押金备注"
              />
            </view>
            <text v-if="item.refundRequest" class="editor-hint danger">退款审核完成前不可修改押金</text>
            <text v-else-if="item.status === 'paid'" class="editor-hint">已缴押金仅可修改备注</text>
            <button
              class="save-button"
              :disabled="Boolean(item.refundRequest)"
              :loading="savingVehicleId === item.vehicleId"
              @click="saveDeposit(item)"
            >
              <UxIcon name="check" :size="28" />
              <text>保存押金设置</text>
            </button>
          </view>
        </view>
      </view>

    </view>
  </UxShell>
</template>

<script setup>
import { computed, reactive, ref } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute } from '../../data/uxbox'
import { fetchAdminDeposits, setVehicleDeposit } from '../../services/adminApi'

const filters = [
  { label: '全部', value: '' },
  { label: '待审核', value: 'refund_pending' },
  { label: '已缴', value: 'paid' },
  { label: '未缴', value: 'unpaid' },
  { label: '已退', value: 'refunded' },
  { label: '无需押金', value: 'waived' }
]
const deposits = ref([])
const loading = ref(false)
const savingVehicleId = ref('')
const keyword = ref('')
const activeFilter = ref('')
const depositForm = reactive({})
const stats = reactive({
  vehicleCount: 0,
  totalAmountCents: 0,
  paidAmountCents: 0,
  unpaidCount: 0,
  pendingRefundCount: 0
})
const overviewItems = computed(() => [
  { label: '押金总额', value: `¥${moneyText(stats.totalAmountCents)}`, tone: '' },
  { label: '已缴金额', value: `¥${moneyText(stats.paidAmountCents)}`, tone: 'success' },
  { label: '未缴车辆', value: String(stats.unpaidCount), tone: 'warning' },
  { label: '待审核', value: String(stats.pendingRefundCount), tone: 'danger' }
])

onShow(loadDeposits)

async function loadDeposits() {
  loading.value = true
  try {
    const data = await fetchAdminDeposits({
      status: activeFilter.value,
      q: keyword.value
    })
    deposits.value = data.items || []
    Object.assign(stats, data.stats || {})
    resetForms(deposits.value)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function resetForms(items) {
  Object.keys(depositForm).forEach((key) => delete depositForm[key])
  items.forEach((item) => {
    depositForm[item.vehicleId] = {
      amountYuan: moneyText(item.amountCents),
      remark: item.remark || ''
    }
  })
}

function selectFilter(value) {
  if (activeFilter.value === value) return
  activeFilter.value = value
  loadDeposits()
}

function resetSearch() {
  keyword.value = ''
  loadDeposits()
}

function amountLocked(item) {
  return item.status === 'paid' || Boolean(item.refundRequest)
}

async function saveDeposit(item) {
  const form = depositForm[item.vehicleId]
  const amountCents = yuanToCents(form.amountYuan)
  if (amountCents < 0) {
    uni.showToast({ title: '押金金额不合法', icon: 'none' })
    return
  }

  savingVehicleId.value = item.vehicleId
  try {
    await setVehicleDeposit(item.vehicleId, {
      amountCents,
      remark: form.remark || ''
    })
    uni.showToast({ title: amountCents > 0 ? '押金设置已保存' : '已设为无需押金', icon: 'success' })
    await loadDeposits()
  } catch (error) {
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    savingVehicleId.value = ''
  }
}

function goReview(item) {
  const requestId = encodeURIComponent(item.refundRequest?.id || '')
  uni.navigateTo({ url: `${getUxRoute('admin_deposit_refunds')}?requestId=${requestId}` })
}

function goRefundHistory() {
  uni.navigateTo({ url: getUxRoute('admin_deposit_refunds') })
}

function statusText(status) {
  const map = {
    unconfigured: '未配置',
    unpaid: '未缴',
    paid: '已缴',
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
  return 'unconfigured'
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

function yuanToCents(value) {
  const number = Number(value || 0)
  if (Number.isNaN(number) || number < 0) return -1
  return Math.round(number * 100)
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
.deposit-content {
  width: 100%;
  margin: 0 auto;
  box-sizing: border-box;
}

.deposit-overview {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  margin-bottom: 22rpx;
  border: 1rpx solid #dbe4ea;
  border-radius: 16rpx;
  overflow: hidden;
  background: #ffffff;
}

.overview-item {
  min-height: 126rpx;
  padding: 22rpx;
  border-right: 1rpx solid #edf1f5;
  border-bottom: 1rpx solid #edf1f5;
  box-sizing: border-box;
}

.overview-item:nth-child(2n) {
  border-right: 0;
}

.overview-item:nth-last-child(-n + 2) {
  border-bottom: 0;
}

.overview-value,
.overview-label {
  display: block;
}

.overview-value {
  color: #172033;
  font-size: 34rpx;
  font-weight: 900;
  line-height: 1.2;
  word-break: break-all;
}

.overview-value.success { color: #15803d; }
.overview-value.warning { color: #a16207; }
.overview-value.danger { color: #dc2626; }

.overview-label {
  margin-top: 8rpx;
  color: #697586;
  font-size: 22rpx;
}

.search-panel,
.deposit-card,
.empty-panel {
  margin-bottom: 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
}

.search-panel,
.deposit-card,
.empty-panel {
  padding: 22rpx;
}

.search-input,
.editor-input {
  height: 80rpx;
  padding: 0 20rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  background: #f8fafc;
  color: #172033;
  font-size: 26rpx;
  box-sizing: border-box;
}

.search-input {
  margin-bottom: 16rpx;
}

.search-actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 16rpx;
}

.search-button,
.review-button,
.save-button {
  margin: 0;
  display: flex;
  align-items: center;
  justify-content: center;
  box-sizing: border-box;
}

.search-button {
  width: 100%;
  height: 66rpx;
  gap: 8rpx;
  border-radius: 16rpx;
  font-size: 24rpx;
  font-weight: 800;
}

.search-button.primary,
.save-button {
  background: #0f8f99;
  color: #ffffff;
}

.search-button.ghost {
  border: 1rpx solid #cbd5e1;
  background: #ffffff;
  color: #334155;
}

.filter-scroll {
  width: 100%;
  margin-bottom: 22rpx;
  white-space: nowrap;
}

.filter-row {
  display: inline-flex;
  gap: 10rpx;
  padding-right: 8rpx;
}

.filter-item {
  height: 60rpx;
  padding: 0 22rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 999rpx;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  background: #ffffff;
  color: #64748b;
  font-size: 23rpx;
  font-weight: 800;
  box-sizing: border-box;
}

.filter-item.active {
  border-color: #0f8f99;
  background: #ecfeff;
  color: #0f8f99;
}

.empty-panel {
  color: #697586;
  font-size: 25rpx;
  text-align: center;
}

.deposit-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 16rpx;
}

.vehicle-main {
  flex: 1;
  min-width: 0;
}

.vehicle-name,
.vehicle-sn,
.amount-label,
.amount-value,
.refund-notice-title,
.refund-notice-desc,
.editor-title,
.editor-label,
.editor-hint {
  display: block;
}

.vehicle-name {
  color: #172033;
  font-size: 30rpx;
  font-weight: 900;
  line-height: 1.3;
  word-break: break-all;
}

.vehicle-sn {
  margin-top: 6rpx;
  color: #697586;
  font-size: 22rpx;
  word-break: break-all;
}

.deposit-status {
  flex-shrink: 0;
  padding: 9rpx 16rpx;
  border-radius: 999rpx;
  font-size: 22rpx;
  font-weight: 900;
  line-height: 1;
}

.deposit-status.paid,
.deposit-status.refunded {
  background: #dcfce7;
  color: #15803d;
}

.deposit-status.unpaid {
  background: #fef3c7;
  color: #a16207;
}

.deposit-status.waived {
  background: #e0f2fe;
  color: #0369a1;
}

.deposit-status.unconfigured {
  background: #f1f5f9;
  color: #64748b;
}

.deposit-user {
  min-height: 66rpx;
  margin-top: 14rpx;
  display: flex;
  align-items: center;
  gap: 10rpx;
  color: #475569;
  font-size: 23rpx;
}

.amount-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 14rpx;
  margin: 8rpx 0 18rpx;
}

.amount-item {
  min-width: 0;
  padding: 18rpx;
  border-radius: 16rpx;
  background: #f8fafc;
}

.amount-label {
  color: #697586;
  font-size: 22rpx;
}

.amount-value {
  margin-top: 6rpx;
  color: #172033;
  font-size: 30rpx;
  font-weight: 900;
  word-break: break-all;
}

.amount-value.paid {
  color: #15803d;
}

.refund-notice {
  margin-bottom: 18rpx;
  padding: 18rpx;
  border: 1rpx solid #fde68a;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 14rpx;
  background: #fffbeb;
}

.refund-notice-main {
  min-width: 0;
  display: flex;
  align-items: center;
  gap: 12rpx;
  color: #a16207;
}

.refund-notice-title {
  color: #854d0e;
  font-size: 23rpx;
  font-weight: 900;
}

.refund-notice-desc {
  margin-top: 5rpx;
  color: #a16207;
  font-size: 20rpx;
}

.review-button {
  flex-shrink: 0;
  height: 58rpx;
  padding: 0 14rpx;
  gap: 4rpx;
  border-radius: 14rpx;
  background: #a16207;
  color: #ffffff;
  font-size: 22rpx;
  font-weight: 900;
}

.deposit-editor {
  padding-top: 18rpx;
  border-top: 1rpx solid #edf1f5;
}

.editor-title {
  margin-bottom: 14rpx;
  color: #172033;
  font-size: 26rpx;
  font-weight: 900;
}

.editor-field {
  margin-bottom: 14rpx;
}

.editor-label {
  margin-bottom: 8rpx;
  color: #64748b;
  font-size: 22rpx;
}

.editor-input[disabled] {
  background: #edf1f5;
  color: #94a3b8;
}

.editor-hint {
  margin-bottom: 14rpx;
  color: #64748b;
  font-size: 21rpx;
}

.editor-hint.danger {
  color: #b91c1c;
}

.save-button {
  width: 100%;
  height: 74rpx;
  gap: 8rpx;
  border-radius: 16rpx;
  font-size: 25rpx;
  font-weight: 900;
}

.save-button[disabled] {
  background: #cbd5e1;
  color: #64748b;
}
</style>
