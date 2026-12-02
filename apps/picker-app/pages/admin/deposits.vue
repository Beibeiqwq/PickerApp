<template>
  <UxShell
    title="押金管理"
    active-tab="profile"
    show-back
    :right-text="wideWeb ? '' : '审核记录'"
    @rightClick="goRefundHistory"
  >
    <view class="ux-content deposit-content">
      <view class="deposit-overview" :class="{ 'deposit-overview-web': wideWeb }">
        <view v-for="item in overviewItems" :key="item.label" class="overview-item">
          <text class="overview-value" :class="item.tone">{{ item.value }}</text>
          <text class="overview-label">{{ item.label }}</text>
        </view>
      </view>

      <view :class="{ 'finance-panel': wideWeb }">
        <view :class="wideWeb ? 'finance-toolbar' : 'search-panel'">
          <text v-if="wideWeb" class="finance-title">押金明细</text>
          <view :class="{ 'finance-search': wideWeb }">
            <input
              v-model="keyword"
              :class="wideWeb ? 'finance-input' : 'search-input'"
              confirm-type="search"
              placeholder="查询车辆名称、SN 或用户"
              @blur="keyword = $event.detail.value"
              @confirm="loadDeposits($event.detail.value)"
            />
            <view :class="wideWeb ? 'finance-search' : 'search-actions'">
              <button :class="wideWeb ? 'finance-button primary' : 'search-button primary'" :loading="loading" :disabled="loading" @click="loadDeposits()">
                <UxIcon v-if="!wideWeb" name="search" :size="26" />
                <text>查询</text>
              </button>
              <button :class="wideWeb ? 'finance-button' : 'search-button ghost'" :disabled="loading" @click="resetSearch">重置</button>
              <button v-if="wideWeb" class="finance-button" @click="goRefundHistory">审核记录</button>
            </view>
          </view>
        </view>

        <view v-if="wideWeb" class="finance-tabs" aria-label="押金状态">
          <button
            v-for="item in filters"
            :key="item.value || 'all'"
            class="finance-tab"
            :class="{ active: activeFilter === item.value }"
            :aria-pressed="activeFilter === item.value"
            :disabled="loading"
            @click="selectFilter(item.value)"
          >{{ item.label }}</button>
        </view>
        <scroll-view v-else class="filter-scroll" scroll-x :show-scrollbar="false">
          <view class="filter-row">
            <view
              v-for="item in filters"
              :key="item.value || 'all'"
              class="filter-item"
              :class="{ active: activeFilter === item.value }"
              @click="selectFilter(item.value)"
            >{{ item.label }}</view>
          </view>
        </scroll-view>

        <view v-if="!wideWeb && loadFailed" class="empty-panel">押金数据加载失败，请重新查询</view>
        <view v-else-if="!wideWeb && deposits.length === 0" class="empty-panel">
          {{ loading ? '正在加载押金数据…' : '暂无相关押金记录' }}
        </view>

        <view :class="{ 'finance-scroll': wideWeb }">
          <view :class="wideWeb ? 'finance-table deposit-table' : 'ux-grid-two'" :role="wideWeb ? 'table' : null" :aria-label="wideWeb ? '押金明细' : null">
            <view v-if="wideWeb" class="finance-row finance-head" role="row">
              <text role="columnheader">车辆</text>
              <text role="columnheader">绑定用户</text>
              <text class="finance-number" role="columnheader">应缴押金</text>
              <text class="finance-number" role="columnheader">已缴押金</text>
              <text role="columnheader">押金状态</text>
              <text class="finance-number" role="columnheader">操作</text>
            </view>

            <view v-for="item in deposits" :key="item.vehicleId" :class="wideWeb ? 'finance-record' : 'deposit-card'">
              <view v-if="wideWeb" class="finance-row" role="row">
                <view role="cell">
                  <text class="finance-copy">{{ item.vehicleName || item.vehicleId }}</text>
                  <text class="finance-caption">{{ item.vehicleSn || item.vehicleId }}</text>
                </view>
                <view role="cell">
                  <text>{{ item.userName || item.username || '未绑定' }}</text>
                  <text v-if="item.username && item.userName && item.username !== item.userName" class="finance-caption">{{ item.username }}</text>
                </view>
                <text class="finance-number" role="cell">¥{{ adminMoney(item.amountCents) }}</text>
                <text class="finance-number" :class="{ 'finance-positive': item.paidCents > 0 }" role="cell">¥{{ adminMoney(item.paidCents) }}</text>
                <view role="cell">
                  <text class="finance-badge" :class="item.refundRequest ? 'amber' : depositTone[item.status]">
                    {{ item.refundRequest ? '退押待审核' : statusText(item.status) }}
                  </text>
                  <text v-if="item.refundRequest" class="finance-caption">申请退还 ¥{{ adminMoney(item.refundRequest.amountCents) }}</text>
                </view>
                <view class="finance-actions" role="cell">
                  <button v-if="item.refundRequest" class="finance-button primary" @click="goReview(item)">去审核</button>
                  <button
                    v-else
                    class="finance-button"
                    :aria-expanded="editingVehicleId === item.vehicleId"
                    :disabled="Boolean(savingVehicleId)"
                    @click="toggleEditor(item)"
                  >{{ editingVehicleId === item.vehicleId ? '收起' : '设置押金' }}</button>
                </view>
              </view>

              <template v-else>
                <view class="deposit-head">
                  <view class="vehicle-main">
                    <text class="vehicle-name">{{ item.vehicleName || item.vehicleId }}</text>
                    <text class="vehicle-sn">{{ item.vehicleSn || item.vehicleId }}</text>
                  </view>
                  <text class="deposit-status" :class="statusClass(item.status)">{{ statusText(item.status) }}</text>
                </view>

                <view class="deposit-user">
                  <UxIcon name="user" :size="28" />
                  <text>{{ item.userName ? item.userName + ' · ' + (item.username || '-') : '暂未绑定用户' }}</text>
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
              </template>

              <view
                v-if="!wideWeb || (editingVehicleId === item.vehicleId && !item.refundRequest)"
                class="deposit-editor"
                :class="{ 'deposit-editor-web': wideWeb }"
              >
                <text v-if="!wideWeb" class="editor-title">押金设置</text>
                <view class="editor-fields">
                  <view class="editor-field">
                    <text class="editor-label">金额（元）</text>
                    <input
                      v-model="depositForm[item.vehicleId].amountYuan"
                      class="editor-input"
                      type="digit"
                      :disabled="amountLocked(item)"
                      placeholder="0 表示无需押金"
                      @blur="depositForm[item.vehicleId].amountYuan = $event.detail.value"
                    />
                  </view>
                  <view class="editor-field">
                    <text class="editor-label">备注</text>
                    <input
                      v-model="depositForm[item.vehicleId].remark"
                      class="editor-input"
                      :disabled="Boolean(item.refundRequest)"
                      placeholder="押金备注"
                      @blur="depositForm[item.vehicleId].remark = $event.detail.value"
                    />
                  </view>
                </view>
                <text v-if="item.refundRequest" class="editor-hint danger">退款审核完成前不可修改押金</text>
                <text v-else-if="item.status === 'paid'" class="editor-hint">已缴押金仅可修改备注</text>
                <button
                  :class="wideWeb ? 'finance-button primary' : 'save-button'"
                  :disabled="Boolean(item.refundRequest) || Boolean(savingVehicleId)"
                  :loading="savingVehicleId === item.vehicleId"
                  @click="saveDeposit(item)"
                >
                  <UxIcon v-if="!wideWeb" name="check" :size="28" />
                  <text>保存押金设置</text>
                </button>
              </view>
            </view>
          </view>
        </view>

        <text v-if="wideWeb && loadFailed" class="finance-state error" role="alert">押金数据加载失败，请重新查询</text>
        <text v-else-if="wideWeb && !deposits.length" class="finance-state">
          {{ loading ? '正在加载押金数据…' : '暂无相关押金记录' }}
        </text>
        <view v-if="wideWeb && deposits.length" class="finance-footer">共 {{ deposits.length }} 条</view>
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
import { useViewport } from '../../stores/viewport'
import { adminMoney } from '../../utils/adminDisplay'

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
const loadFailed = ref(false)
const savingVehicleId = ref('')
const editingVehicleId = ref('')
const keyword = ref('')
const activeFilter = ref('')
const depositForm = reactive({})
const { viewport, isSplitView } = useViewport()
const wideWeb = computed(() => viewport.isH5 && isSplitView.value)
const depositTone = { paid: 'green', unpaid: 'amber', refunded: 'green', waived: 'blue' }
const stats = reactive({
  vehicleCount: 0,
  totalAmountCents: 0,
  paidAmountCents: 0,
  unpaidCount: 0,
  pendingRefundCount: 0
})
const overviewItems = computed(() => [
  { label: '押金总额', value: `¥${adminMoney(stats.totalAmountCents)}`, tone: '' },
  { label: '已缴金额', value: `¥${adminMoney(stats.paidAmountCents)}`, tone: 'success' },
  { label: '未缴车辆', value: String(stats.unpaidCount), tone: 'warning' },
  { label: '待审核', value: String(stats.pendingRefundCount), tone: 'danger' }
])

onShow(() => loadDeposits())

async function loadDeposits(query = keyword.value) {
  if (loading.value) return
  loading.value = true
  loadFailed.value = false
  try {
    const data = await fetchAdminDeposits({
      status: activeFilter.value,
      q: query
    })
    deposits.value = data.items || []
    Object.assign(stats, data.stats || {})
    resetForms(deposits.value)
    if (!deposits.value.some((item) => item.vehicleId === editingVehicleId.value)) {
      editingVehicleId.value = ''
    }
  } catch (error) {
    loadFailed.value = true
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
  if (loading.value || activeFilter.value === value) return
  activeFilter.value = value
  editingVehicleId.value = ''
  loadDeposits()
}

function resetSearch() {
  keyword.value = ''
  loadDeposits()
}

function toggleEditor(item) {
  editingVehicleId.value = editingVehicleId.value === item.vehicleId ? '' : item.vehicleId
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
    editingVehicleId.value = ''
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

<style scoped src="../../styles/admin-finance.css"></style>

<style scoped>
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

.search-panel,
.empty-panel {
  margin-bottom: 22rpx;
}

.deposit-card {
  display: flex;
  flex-direction: column;
}

.deposit-card .deposit-editor {
  display: flex;
  flex: 1;
  flex-direction: column;
}

.deposit-card .editor-label {
  display: block;
}

.deposit-card .save-button {
  margin-top: auto;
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

.deposit-overview-web {
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 12px;
  margin-bottom: 18px;
  border: 0;
  background: transparent;
}

.deposit-overview-web .overview-item {
  display: flex;
  flex-direction: column;
  justify-content: center;
  gap: 6px;
  min-height: 82px;
  padding: 13px 16px;
  border: 1px solid #e2e8f0;
  border-radius: 12px;
  background: #fff;
}

.deposit-overview-web .overview-label {
  order: -1;
  margin: 0;
  font-size: 13px;
}

.deposit-overview-web .overview-value {
  font-size: 23px;
  font-weight: 750;
  font-variant-numeric: tabular-nums;
  overflow-wrap: anywhere;
  word-break: normal;
}

.deposit-table {
  --finance-table-width: 700px;
  --finance-columns: minmax(132px, 1.45fr) minmax(92px, 1.05fr) minmax(86px, 0.85fr) minmax(86px, 0.85fr) minmax(112px, 1fr) minmax(80px, 0.7fr);
}

.deposit-editor-web {
  display: flex;
  align-items: flex-end;
  flex-wrap: wrap;
  gap: 12px;
  padding: 14px 18px;
  border-top: 1px solid #dce8ed;
  background: #f3f8f9;
}

.deposit-editor-web .editor-fields {
  display: grid;
  flex: 1;
  grid-template-columns: minmax(105px, 140px) minmax(170px, 1fr);
  gap: 12px;
}

.deposit-editor-web .editor-field,
.deposit-editor-web .editor-hint {
  margin-bottom: 0;
}

.deposit-editor-web .editor-hint {
  align-self: center;
}

.deposit-editor-web .editor-input {
  height: 36px;
  border-radius: 8px;
  background: #fff;
}

.deposit-editor-web .editor-input[disabled] {
  background: #edf1f5;
}
</style>
