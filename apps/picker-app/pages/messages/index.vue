<template>
  <UxShell
    :title="pageTitle"
    active-tab="message"
    :show-back="fromVehicle"
    :right-text="adminMode ? '发布' : ''"
    @rightClick="goPublish"
  >
    <view class="ux-content">
      <view class="message-panel">
        <view class="message-toolbar">
          <view class="message-search">
            <UxIcon name="search" :size="26" />
            <input
              v-model="vehicleKeyword"
              confirm-type="search"
              maxlength="120"
              :placeholder="adminMode ? '搜索车辆名称、SN 或 ID' : '搜索车辆名称、SN 或绑定码'"
              aria-label="搜索车辆消息"
              @confirm="searchVehicle($event.detail.value)"
            />
            <button
              v-if="vehicleKeyword || appliedKeyword"
              class="message-clear"
              aria-label="清除车辆搜索"
              @click="searchVehicle('')"
            >清除</button>
          </view>
          <button class="message-button primary" @click="searchVehicle(vehicleKeyword)">搜索</button>
          <button class="message-button" :disabled="loading" @click="loadMessages()">刷新</button>
          <button
            class="message-button message-read-all"
            :loading="markingAllRead"
            :disabled="loading || markingAllRead"
            @click="handleMarkAllRead"
          >全部已读</button>
        </view>

        <view v-if="vehicleId" class="message-scope">
          <text>仅查看当前车辆</text>
          <button class="message-clear" @click="clearVehicleScope">查看全部车辆</button>
        </view>

        <view class="message-tabs" aria-label="消息类别">
          <button
            v-for="category in categories"
            :key="category.type"
            class="message-tab"
            :class="{ active: category.type === activeType }"
            :aria-pressed="category.type === activeType"
            @click="selectType(category.type)"
          >{{ category.label }}</button>
        </view>

        <view class="message-list" :class="{ 'is-table': wideWeb }" :role="wideWeb ? 'table' : undefined" aria-label="消息列表">
          <view v-if="wideWeb" class="message-row message-head" role="row">
            <text role="columnheader">消息</text>
            <text role="columnheader">类别</text>
            <text role="columnheader">消息来源</text>
            <text role="columnheader">时间</text>
            <text class="message-end" role="columnheader">操作</text>
          </view>
          <view
            v-for="item in messages"
            :key="item.id"
            class="message-row message-record"
            :class="{ unread: !item.read }"
            :role="wideWeb ? 'row' : undefined"
            @click="openMessage(item)"
          >
            <view class="message-main" :role="wideWeb ? 'cell' : undefined">
              <view class="message-mark" :class="item.level">
                <UxIcon :name="messageIcon(item)" :size="30" />
              </view>
              <view class="message-copy">
                <view class="message-title">
                  <text>{{ item.title }}</text>
                  <text v-if="!item.read" class="message-unread">未读</text>
                </view>
                <text v-if="item.content" class="message-content">{{ item.content }}</text>
              </view>
            </view>
            <view :role="wideWeb ? 'cell' : undefined">
              <text class="message-badge" :class="item.level">{{ categoryLabel(item) }}</text>
            </view>
            <view class="message-source" :role="wideWeb ? 'cell' : undefined">
              <text>{{ item.vehicleName || item.vehicleSn || item.senderName || '—' }}</text>
              <text v-if="item.vehicleName && item.vehicleSn" class="message-caption">{{ item.vehicleSn }}</text>
            </view>
            <text class="message-time" :role="wideWeb ? 'cell' : undefined">{{ formatTime(item.createdAt) }}</text>
            <view class="message-row-actions" :role="wideWeb ? 'cell' : undefined">
              <button v-if="actionLabel(item)" class="message-button" @click.stop="openMessage(item)">{{ actionLabel(item) }}</button>
            </view>
          </view>
        </view>

        <view v-if="failed" class="message-state error" role="alert">消息加载失败，请刷新重试</view>
        <view v-else-if="!messages.length" class="message-state">
          {{ loading ? '正在加载消息…' : activeType || appliedKeyword ? '没有符合条件的消息' : '暂无消息' }}
        </view>
        <view v-if="messages.length" class="message-footer">
          <text>已显示 {{ messages.length }} 条消息</text>
          <button
            v-if="nextCursor"
            class="message-button"
            :loading="loadingMore"
            :disabled="loading"
            @click="loadMessages(true)"
          >加载更多</button>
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
import { fetchMessagePage, markAllMessagesRead, markMessageRead } from '../../services/businessApi'
import { useViewport } from '../../stores/viewport'

const PAGE_SIZE = 20
const categories = [
  { type: '', label: '全部' },
  { type: 'vehicle_alert', label: '车辆告警' },
  { type: 'support_request', label: '故障求助' },
  { type: 'announcement', label: '公告' },
  { type: 'deposit_refund_request', label: '押金审核' },
  { type: 'automatic', label: '自动提醒' }
]
const categoryLabels = Object.fromEntries(categories.map(({ type, label }) => [type, label]))
const messages = ref([])
const loading = ref(false)
const loadingMore = ref(false)
const markingAllRead = ref(false)
const failed = ref(false)
const nextCursor = ref('')
const vehicleId = ref('')
const fromVehicle = ref(false)
const vehicleKeyword = ref('')
const appliedKeyword = ref('')
const activeType = ref('')
const adminMode = computed(() => getCurrentUser()?.role === 'admin')
const pageTitle = computed(() => vehicleId.value ? '当前车辆消息' : '消息中心')
const { viewport, isSplitView } = useViewport()
const wideWeb = computed(() => viewport.isH5 && isSplitView.value)
let requestVersion = 0

onLoad((options = {}) => {
  vehicleId.value = options.vehicleId || options.id || ''
  fromVehicle.value = Boolean(vehicleId.value)
})
onShow(() => {
  // 从消息处理页返回时保留已经加载的历史记录。
  if (!loading.value && messages.value.length <= PAGE_SIZE) loadMessages()
})

async function loadMessages(append = false) {
  if (append && (loading.value || !nextCursor.value)) return
  const version = ++requestVersion
  loading.value = true
  loadingMore.value = append
  failed.value = false
  try {
    const page = await fetchMessagePage({
      vehicleId: vehicleId.value,
      type: activeType.value,
      vehicleQuery: appliedKeyword.value,
      before: append ? nextCursor.value : '',
      limit: PAGE_SIZE
    })
    if (version !== requestVersion) return
    messages.value = append ? messages.value.concat(page.items) : page.items
    nextCursor.value = page.nextCursor
  } catch {
    if (version === requestVersion) failed.value = true
  } finally {
    if (version === requestVersion) {
      loading.value = false
      loadingMore.value = false
    }
  }
}

function reloadFilteredMessages() {
  messages.value = []
  nextCursor.value = ''
  loadMessages()
}

function selectType(type) {
  if (type === activeType.value) return
  activeType.value = type
  reloadFilteredMessages()
}

function searchVehicle(value) {
  vehicleKeyword.value = String(value || '').trim()
  appliedKeyword.value = vehicleKeyword.value
  reloadFilteredMessages()
}

function clearVehicleScope() {
  vehicleId.value = ''
  reloadFilteredMessages()
}

async function handleMarkAllRead() {
  if (loading.value || markingAllRead.value) return
  markingAllRead.value = true
  const version = requestVersion
  try {
    const { updatedCount } = await markAllMessagesRead()
    if (version === requestVersion) {
      for (const item of messages.value) item.read = true
    } else {
      await loadMessages()
    }
    uni.showToast({ title: updatedCount ? '全部消息已读' : '暂无未读消息', icon: 'none' })
  } catch (error) {
    uni.showToast({ title: error.message || '标为全部已读失败', icon: 'none' })
  } finally {
    markingAllRead.value = false
  }
}

async function openMessage(item) {
  const read = await ensureRead(item)
  if (isDepositRefundMessage(item)) return openDepositRefundMessage(item)
  if (isFaultMessage(item)) return openFaultMessage(item)
  if (hasAutomaticTarget(item)) return openAutomaticMessage(item)
  uni.showToast({ title: read ? '消息已读' : '标为已读失败', icon: 'none' })
}

function openDepositRefundMessage(item) {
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

function openFaultMessage(item) {
  const query = item.faultId
    ? `?id=${encodeURIComponent(item.faultId)}`
    : `?vehicleId=${encodeURIComponent(item.vehicleId || '')}`
  uni.navigateTo({ url: `${getUxRoute('picker_robot_fault_details')}${query}` })
}

function openAutomaticMessage(item) {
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
    openFaultMessage(item)
    return
  }
  if (['task_started', 'task_completed', 'task_failed'].includes(item.eventType)) {
    uni.navigateTo({ url: `${getUxRoute('picker_robot_real_time_status')}${vehicleQuery}` })
  }
}

async function ensureRead(item) {
  if (item.read) return true
  try {
    await markMessageRead(item.id)
    item.read = true
    return true
  } catch {
    return false
  }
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

function categoryLabel(item) {
  const type = isDepositRefundMessage(item) ? 'deposit_refund_request' : item.type
  return categoryLabels[type] || '消息'
}

function actionLabel(item) {
  if (isDepositRefundMessage(item)) return adminMode.value && item.type === 'deposit_refund_request' ? '去审核' : '查看押金'
  if (isFaultMessage(item)) return '去处理'
  if (hasAutomaticTarget(item)) return '去查看'
  return item.read ? '' : '标为已读'
}

function goPublish() {
  if (!adminMode.value) return
  uni.navigateTo({ url: getUxRoute('admin_announcements') })
}

function messageIcon(item) {
  if (isDepositRefundMessage(item)) return 'wallet'
  if (item.type === 'announcement') return 'bell'
  if (isFaultMessage(item)) return 'alert'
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
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}
</script>

<style scoped>
.message-panel {
  min-width: 0;
  overflow: hidden;
  border: 1px solid #e2e8f0;
  border-radius: 12px;
  background: #fff;
}

.message-toolbar,
.message-search,
.message-tabs,
.message-scope,
.message-footer {
  display: flex;
  align-items: center;
  gap: 8px;
}

.message-toolbar {
  flex-wrap: wrap;
  padding: 14px 16px 10px;
}

.message-search {
  flex: 0 1 340px;
  min-width: 180px;
  min-height: 36px;
  padding: 0 10px;
  border: 1px solid #ccd7e3;
  border-radius: 8px;
  box-sizing: border-box;
  color: #52647a;
}

.message-search input {
  flex: 1;
  min-width: 0;
  color: #172033;
  font-size: 13px;
}

.message-clear,
.message-button,
.message-tab {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  min-height: 34px;
  margin: 0;
  padding: 0 10px;
  border: 1px solid #d1dde7;
  border-radius: 8px;
  background: #fff;
  color: #285468;
  font-size: 13px;
  font-weight: 600;
  line-height: 1.2;
  white-space: nowrap;
}

.message-clear::after,
.message-button::after,
.message-tab::after {
  border: 0;
}

.message-clear {
  padding: 0 3px;
  border: 0;
  background: transparent;
  color: #096a74;
  font-size: 12px;
}

.message-button.primary {
  border-color: #096a74;
  background: #096a74;
  color: #fff;
}

.message-button[disabled] {
  opacity: .55;
}

.message-read-all {
  margin-left: auto;
}

.message-tabs {
  flex-wrap: wrap;
  gap: 4px;
  padding: 0 16px 12px;
}

.message-tab {
  min-height: 32px;
  border-color: transparent;
  color: #52647a;
}

.message-tab.active {
  background: #e8f5f6;
  color: #096a74;
}

.message-scope {
  margin: 0 16px 8px;
  color: #536377;
  font-size: 13px;
}

.message-list {
  color: #34445a;
  font-size: 13px;
}

.message-row {
  display: grid;
  align-items: start;
  gap: 12px;
  box-sizing: border-box;
}

/* #ifdef MP-WEIXIN */
.message-row > view,
.message-row > text
/* #endif */
/* #ifndef MP-WEIXIN */
.message-row > *
/* #endif */
{
  min-width: 0;
  overflow-wrap: anywhere;
}

.is-table .message-row {
  grid-template-columns: minmax(0, 1.8fr) minmax(72px, .55fr) minmax(96px, .8fr) minmax(108px, .65fr) 90px;
  padding: 12px 16px;
}

.message-head {
  align-items: center;
  border-top: 1px solid #e2e8f0;
  background: #f5f8fb;
  color: #536377;
  font-size: 12px;
  font-weight: 700;
}

.message-record + .message-record {
  border-top: 1px solid #edf1f5;
}

.message-record.unread {
  background: #f5fbfc;
}

.is-table .message-record:hover {
  background: #eef8f9;
}

.message-main {
  display: flex;
  align-items: flex-start;
  gap: 9px;
}

.message-copy {
  min-width: 0;
}

.message-mark {
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  width: 30px;
  height: 30px;
  border-radius: 8px;
  background: #e8f5f6;
  color: #096a74;
}

.message-title {
  display: flex;
  align-items: baseline;
  flex-wrap: wrap;
  gap: 4px 7px;
  color: #172033;
  font-weight: 700;
}

.message-unread {
  color: #096a74;
  font-size: 11px;
}

.message-content,
.message-caption {
  display: block;
  margin-top: 4px;
  color: #536377;
  line-height: 1.5;
  white-space: pre-line;
  overflow-wrap: anywhere;
}

.message-caption,
.message-time {
  color: #64748b;
  font-size: 12px;
}

.message-time {
  font-variant-numeric: tabular-nums;
}

.message-badge {
  display: inline-block;
  padding: 3px 7px;
  border-radius: 999px;
  background: #edf2f7;
  color: #536377;
  font-size: 12px;
  white-space: nowrap;
}

.message-mark.warn,
.message-badge.warn {
  background: #fef4df;
  color: #815815;
}

.message-mark.danger,
.message-badge.danger {
  background: #fceae8;
  color: #b42318;
}

.message-end,
.message-row-actions {
  text-align: right;
}

.message-row-actions .message-button {
  min-height: 30px;
  padding: 0 7px;
  font-size: 12px;
}

.message-list:not(.is-table) {
  display: grid;
  gap: 8px;
  padding: 0 12px 12px;
}

.message-list:not(.is-table) .message-record {
  grid-template-columns: auto minmax(0, 1fr) auto;
  grid-template-rows: 1fr auto auto;
  align-items: start;
  gap: 8px;
  padding: 12px;
  border: 1px solid #e6edf3;
  border-radius: 9px;
}

.message-list:not(.is-table) .message-main {
  grid-column: 1 / -1;
}

.message-list:not(.is-table) .message-source {
  grid-column: 2;
  align-self: center;
}

.message-list:not(.is-table) .message-time {
  grid-column: 1 / 3;
  grid-row: 3;
}

.message-list:not(.is-table) .message-row-actions {
  grid-column: 3;
  grid-row: 2 / 4;
  align-self: end;
}

@media (min-width: 768px) {
  .message-list:not(.is-table) {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }
}

.message-footer,
.message-state {
  border-top: 1px solid #edf1f5;
  color: #64748b;
  font-size: 13px;
}

.message-footer {
  justify-content: space-between;
  padding: 10px 16px;
}

.message-state {
  padding: 28px 16px;
  text-align: center;
}

.message-state.error {
  color: #b42318;
}

@media (max-width: 480px) {
  .message-search {
    flex-basis: 100%;
  }
}
</style>
