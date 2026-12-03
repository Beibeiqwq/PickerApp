<template>
  <UxShell title="小车详情" show-back>
    <view class="ux-content robot-detail-content">
      <view v-if="!vehicleId" class="ux-summary-card">
        <view class="ux-result-icon">
          <UxIcon name="alert" :size="44" />
        </view>
        <text class="ux-summary-title">请选择小车</text>
        <text class="ux-summary-value">-</text>
        <text class="ux-summary-desc">请从小车列表进入详情页。</text>
      </view>

      <template v-else>
        <view class="ux-split-layout">
          <view class="ux-split-panel">
            <view class="robot-detail-card">
              <image class="robot-cover" :src="robotImage" mode="aspectFill" />
              <view class="robot-info">
                <view class="ux-between">
                  <text class="robot-title">{{ displayVehicle.name || displayVehicle.sn || '小车' }}</text>
                  <text class="status-badge" :class="statusClass">{{ statusText }}</text>
                </view>
                <view class="detail-row">
                  <text>设备编号</text>
                  <text>{{ displayVehicle.sn || '-' }}</text>
                </view>
                <view class="detail-row">
                  <text>所属鸡房</text>
                  <text>{{ henhouseText }}</text>
                </view>
                <view class="detail-row">
                  <text>绑定时间</text>
                  <text>{{ formatDate(displayVehicle.bindingStartedAt) || '-' }}</text>
                </view>
                <!-- #ifdef H5 -->
                <button v-if="adminMode" class="studio-button" :disabled="openingStudio"
                  :loading="openingStudio" @click="openStudio">打开车端控制台</button>
                <!-- #endif -->
              </view>
            </view>

            <view v-if="loading" class="empty-card">正在加载后端数据...</view>

            <view v-if="depositBlocked" class="blocked-card">
              <view class="blocked-icon">
                <UxIcon name="wallet" :size="34" />
              </view>
              <view class="blocked-body">
                <text class="blocked-title">小车暂不可用</text>
                <text class="blocked-desc">{{ depositMessage }}</text>
              </view>
              <button class="blocked-button" @click.stop="goDeposit">缴纳</button>
            </view>

            <view class="ux-card">
              <text class="ux-section-title">基础信息</text>
              <view v-if="adminMode" class="ux-info-row">
                <text class="ux-info-label">小车 ID</text>
                <VehicleId :vehicle-id="vehicleId" :show-label="false" />
              </view>
              <view v-else class="ux-info-row">
                <text class="ux-info-label">绑定码</text>
                <VehicleId v-if="displayVehicle.bindingCode" :vehicle-id="displayVehicle.bindingCode" label="绑定码" :show-label="false" />
                <text v-else class="ux-info-value">{{ loading ? '加载中' : '未发放' }}</text>
              </view>
              <view v-if="adminMode" class="ux-info-row">
                <text class="ux-info-label">全局备注</text>
                <text class="ux-info-value">{{ displayVehicle.remark || '-' }}</text>
              </view>
              <view class="ux-info-row">
                <text class="ux-info-label">我的备注</text>
                <text class="ux-info-value">{{ displayVehicle.userRemark || '-' }}</text>
              </view>
              <view class="ux-info-row">
                <text class="ux-info-label">最后在线</text>
                <text class="ux-info-value">{{ formatTime(displayVehicle.lastOnlineAt) }}</text>
              </view>
            </view>

            <view class="ux-card">
              <text class="ux-section-title">租赁与押金</text>
              <view class="ux-info-row">
                <text class="ux-info-label">扣费金额</text>
                <text class="ux-info-value">¥{{ moneyText(displayVehicle.billingAmountCents) }}/天</text>
              </view>
              <view class="ux-info-row">
                <text class="ux-info-label">租赁截止</text>
                <text class="ux-info-value">{{ formatDate(displayVehicle.leaseExpiresAt) || '长期租赁' }}</text>
              </view>
              <view class="ux-info-row">
                <text class="ux-info-label">押金状态</text>
                <text class="ux-info-value" :class="{ danger: depositBlocked }">{{ depositStatusText }}</text>
              </view>
              <view class="ux-info-row">
                <text class="ux-info-label">待缴押金</text>
                <text class="ux-info-value" :class="{ danger: depositBlocked }">¥{{ moneyText(depositPendingCents) }}</text>
              </view>
              <view class="ux-info-row">
                <text class="ux-info-label">当前欠费</text>
                <text class="ux-info-value" :class="{ danger: billingBlocked }">¥{{ moneyText(overdueCents) }}</text>
              </view>
            </view>

            <view class="action-list">
              <button v-if="features?.simulatedRecharge" class="ux-action-button" @click="goRecharge">
                <UxIcon name="wallet" :size="30" />
                <text>充值</text>
              </button>
              <button class="ux-action-button ghost" @click="goRental">
                <UxIcon name="list" :size="30" />
                <text>查看租赁信息</text>
              </button>
              <button class="ux-action-button ghost" @click="goStatus">
                <UxIcon name="activity" :size="30" />
                <text>查看实时状态</text>
              </button>
              <button class="ux-action-button ghost" @click="goMessages">
                <UxIcon name="message" :size="30" />
                <text>消息中心</text>
              </button>
            </view>
          </view>
          <view class="ux-split-panel">
            <view class="status-list">
              <view v-for="item in metricCards" :key="item.label" class="status-card">
                <view class="metric-left">
                  <view class="metric-icon">
                    <UxIcon :name="item.icon" :size="34" />
                  </view>
                  <view>
                    <text class="metric-label">{{ item.label }}</text>
                    <view class="metric-value-row">
                      <text class="metric-value">{{ item.value }}</text>
                      <text v-if="item.unit" class="metric-unit">{{ item.unit }}</text>
                    </view>
                  </view>
                </view>
              </view>
              <text class="status-update">最后更新：{{ status.updatedAt || formatTime(displayVehicle.updatedAt) }}</text>
            </view>

            <view class="ux-card">
              <text class="ux-section-title">小车状态</text>
              <view class="ux-info-row">
                <text class="ux-info-label">外设</text>
                <text class="ux-info-value">{{ status.devices.length ? status.devices.length + ' 项' : '暂无数据' }}</text>
              </view>
              <view class="ux-info-row">
                <text class="ux-info-label">机械臂</text>
                <text class="ux-info-value">{{ status.arm.level === 'UNKNOWN' ? '暂无数据' : levelText(status.arm.level) }}</text>
              </view>
              <view class="ux-info-row">
                <text class="ux-info-label">导航</text>
                <text class="ux-info-value">{{ status.route.state === 'UNKNOWN' ? '暂无数据' : status.route.state }}</text>
              </view>
            </view>
            <view class="ux-card">
              <view class="ux-between message-head">
                <text class="ux-section-title">最新消息</text>
                <text class="section-link" @click="goMessages">查看全部</text>
              </view>
              <view v-if="messageLoading" class="inline-empty">正在加载消息...</view>
              <view v-else-if="latestMessages.length === 0" class="inline-empty">暂无当前小车消息</view>
              <view
                v-for="item in latestMessages"
                :key="item.id"
                class="message-item"
                :class="item.level"
                @click="openMessage(item)"
              >
                <view class="message-icon">
                  <UxIcon :name="messageIcon(item.level)" :size="28" />
                </view>
                <view class="message-body">
                  <view class="ux-between">
                    <text class="message-title">{{ item.title }}</text>
                    <text class="message-time">{{ shortTime(item.createdAt) }}</text>
                  </view>
                  <text class="message-desc">{{ item.content || '-' }}</text>
                </view>
              </view>
            </view>
          </view>
        </view>
      </template>
    </view>
  </UxShell>
</template>

<script setup>
import { useCustomerFeatures } from '../../stores/features'
import { computed, ref } from 'vue'
import { onLoad, onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import VehicleId from '../../components/uxbox/VehicleId.vue'
import { getUxRobotImage, getUxRoute } from '../../data/uxbox'
import { fetchMessages, markMessageRead } from '../../services/businessApi'
import { useVehicleStatus } from '../../composables/useVehicleStatus'
import { fetchVehicles } from '../../services/vehicleApi'
import { isAdmin } from '../../stores/session'
// #ifdef H5
import { request } from '../../services/request'
// #endif

const { features } = useCustomerFeatures()
const vehicleId = ref('')
const routeName = ref('')
const routeHenhouseName = ref('')
const routeHenhouseId = ref('')
const vehicle = ref(null)
const adminMode = ref(false)
const { status, hasStatus } = useVehicleStatus(vehicleId)
const messages = ref([])
const loading = ref(false)
const messageLoading = ref(false)

// #ifdef H5
const openingStudio = ref(false)

async function openStudio() {
  if (openingStudio.value) return
  openingStudio.value = true
  try {
    const { url, code } = await request({
      url: `/api/admin/vehicles/${encodeURIComponent(vehicleId.value)}/studio-session`,
      method: 'POST'
    })
    const form = document.createElement('form')
    form.method = 'POST'
    form.action = url
    const field = document.createElement('input')
    field.type = 'hidden'
    field.name = 'code'
    field.value = code
    form.append(field)
    document.body.append(form)
    form.submit()
    form.remove()
  } catch (error) {
    uni.showToast({ title: error.message || '无法打开车端控制台', icon: 'none' })
  } finally {
    openingStudio.value = false
  }
}
// #endif

const displayVehicle = computed(() => vehicle.value || {
  id: vehicleId.value,
  name: routeName.value,
  sn: '',
  henhouseId: routeHenhouseId.value,
  henhouseName: routeHenhouseName.value
})
const depositBlocked = computed(() => Boolean(
  hasStatus.value ? status.value.depositBlocked : displayVehicle.value.depositBlocked
))
const billingBlocked = computed(() => Boolean(
  hasStatus.value ? status.value.billingBlocked : displayVehicle.value.billingBlocked
))
const overdueCents = computed(() => hasStatus.value ? status.value.overdueCents : displayVehicle.value.overdueCents)
const depositPendingCents = computed(() => hasStatus.value ? status.value.depositPendingCents : displayVehicle.value.depositPendingCents)
const pickupCount = computed(() => status.value.collectedEggsToday ?? status.value.eggCount ?? status.value.pickupCount ??
  displayVehicle.value.collectedEggsToday ?? displayVehicle.value.eggCount ?? displayVehicle.value.pickupCount ?? '-')
const depositMessage = computed(() => {
  return status.value.depositMessage ||
    displayVehicle.value.depositMessage ||
    '该小车押金未缴纳，暂不能查看实时状态或投入使用。'
})
const batteryText = computed(() => {
  const value = status.value.battery?.percent ?? displayVehicle.value.batteryPercent
  return typeof value === 'number' ? `${value.toFixed(1)}` : '-'
})
const weightAvailable = computed(() => status.value.weightValid === true && typeof status.value.totalWeightKg === 'number')
const totalWeightText = computed(() => {
  if (status.value.weightOverload) return '超载'
  if (!weightAvailable.value) return '暂无数据'
  return status.value.totalWeightKg.toFixed(2)
})
const loadRateText = computed(() => {
  if (status.value.weightOverload) return '超载'
  if (!weightAvailable.value || typeof status.value.loadRatePercent !== 'number') return '暂无数据'
  return status.value.loadRatePercent.toFixed(1)
})
const statusText = computed(() => {
  if (depositBlocked.value) return '押金未缴'
  if (billingBlocked.value) return status.value.billingReason || displayVehicle.value.billingReason || '欠费暂停'
  return status.value.overall?.text || levelText(displayVehicle.value.overallLevel)
})
const statusClass = computed(() => {
  if (depositBlocked.value || billingBlocked.value) return 'danger'
  const level = String(status.value.overall?.level || displayVehicle.value.overallLevel || '').toUpperCase()
  if (level === 'ERROR') return 'danger'
  if (level === 'WARN') return 'warn'
  if (hasStatus.value ? status.value.connected : displayVehicle.value.online) return 'ok'
  return 'unknown'
})
const depositStatusText = computed(() => {
  if (depositBlocked.value) return '未缴'
  const map = {
    paid: '已缴',
    unpaid: '未缴',
    refunded: '已退',
    waived: '无需押金'
  }
  return map[hasStatus.value ? status.value.depositStatus : displayVehicle.value.depositStatus] || '无需押金'
})
const henhouseText = computed(() => displayVehicle.value.henhouseName || displayVehicle.value.henhouseId || '-')
const latestMessages = computed(() => messages.value.slice(0, 2))
const robotImage = computed(() => getUxRobotImage(displayVehicle.value))
const metricCards = computed(() => [
  { label: '电池电量', value: batteryText.value, unit: batteryText.value === '-' ? '' : '%', icon: 'zap' },
  { label: '取货数量', value: pickupCount.value, unit: '', icon: 'egg' },
  { label: '总重量', value: totalWeightText.value, unit: weightAvailable.value ? 'kg' : '', icon: 'weight' },
  { label: '负载率', value: loadRateText.value, unit: weightAvailable.value && typeof status.value.loadRatePercent === 'number' ? '%' : '', icon: 'package' }
])

onLoad((options) => {
  vehicleId.value = options.vehicleId || options.id || ''
  routeName.value = decodeURIComponent(options.name || '')
  routeHenhouseId.value = options.henhouseId || ''
  routeHenhouseName.value = decodeURIComponent(options.henhouseName || '')
})

onShow(() => {
  adminMode.value = isAdmin()
  loadDetail()
  loadMessages()
})

async function loadDetail() {
  if (!vehicleId.value) return
  loading.value = true
  try {
    const vehicleData = await fetchVehicles()
    vehicle.value = (vehicleData.items || []).find((item) => item.id === vehicleId.value) || displayVehicle.value
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

async function loadMessages() {
  if (!vehicleId.value) return
  messageLoading.value = true
  try {
    messages.value = await fetchMessages(vehicleId.value)
  } catch (error) {
    uni.showToast({ title: error.message || '消息加载失败', icon: 'none' })
  } finally {
    messageLoading.value = false
  }
}

function goStatus() {
  if (depositBlocked.value) {
    uni.showModal({
      title: '押金未缴',
      content: depositMessage.value,
      confirmText: '去缴纳',
      confirmColor: '#0f8f99',
      success: (res) => {
        if (res.confirm) goDeposit()
      }
    })
    return
  }
  uni.navigateTo({ url: `${getUxRoute('picker_robot_real_time_status')}?vehicleId=${vehicleId.value}` })
}

function goRental() {
  uni.navigateTo({ url: `${getUxRoute('picker_robot_rental_status')}?vehicleId=${vehicleId.value}` })
}

function goRecharge() {
  uni.navigateTo({ url: getUxRoute('top_up_account') })
}

function goDeposit() {
  uni.navigateTo({ url: `${getUxRoute('picker_robot_deposit_info')}?vehicleId=${vehicleId.value}` })
}

function goMessages() {
  uni.navigateTo({ url: `${getUxRoute('picker_robot_message_center')}?vehicleId=${vehicleId.value}` })
}

async function openMessage(item) {
  if (!item.read) {
    try {
      await markMessageRead(item.id)
      item.read = true
    } catch {}
  }
  if (item.level === 'danger') {
    uni.navigateTo({ url: `${getUxRoute('picker_robot_fault_details')}?vehicleId=${item.vehicleId || vehicleId.value}` })
  }
}

function levelText(level) {
  const map = {
    OK: '正常',
    WARN: '告警',
    ERROR: '故障'
  }
  return map[String(level || '').toUpperCase()] || '等待数据'
}

function messageIcon(level) {
  if (level === 'danger') return 'alert'
  if (level === 'warn') return 'bell'
  return 'message'
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

function formatTime(value) {
  if (!value || value === '-') return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}

function formatDate(value) {
  if (!value || value === '-') return ''
  const text = String(value)
  const match = text.match(/^(\d{4})-(\d{2})-(\d{2})/)
  if (match) return `${match[1]}-${match[2]}-${match[3]}`
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`
}

function shortTime(value) {
  if (!value) return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}
</script>

<style scoped>
.studio-button {
  margin: 18rpx 0 0;
  background: #0f8f99;
  color: #fff;
  border-radius: 16rpx;
  font-size: 25rpx;
  font-weight: 800;
}

@media (min-width: 768px) {
  .studio-button {
    display: flex;
    align-items: center;
    justify-content: center;
    min-height: 48px;
    padding: 8px 16px;
    font-size: 16px;
    line-height: 1.25;
  }
}

.robot-detail-content {
  width: 100%;
  margin: 0 auto;
  box-sizing: border-box;
}

.robot-detail-card {
  margin-bottom: 22rpx;
  padding: 0;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  overflow: hidden;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.robot-cover {
  width: 100%;
  height: 390rpx;
  background: #eef2f7;
}

.robot-info {
  padding: 24rpx;
}

.robot-title {
  overflow-wrap: anywhere;
  flex: 1;
  min-width: 0;
  color: #172033;
  font-size: 34rpx;
  font-weight: 900;
  line-height: 1.25;
}

.detail-row {
  min-height: 70rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 20rpx;
  border-top: 1rpx solid #edf1f5;
  color: #697586;
  font-size: 25rpx;
}

.detail-row:first-of-type {
  margin-top: 16rpx;
}

.detail-row text:last-child {
  color: #172033;
  font-weight: 800;
  text-align: right;
  word-break: break-all;
}

.status-badge {
  flex-shrink: 0;
  padding: 8rpx 14rpx;
  border-radius: 999rpx;
  background: #f1f5f9;
  color: #64748b;
  font-size: 22rpx;
  font-weight: 800;
}

.status-badge.ok {
  background: #dbeafe;
  color: #1d4ed8;
}

.status-badge.warn {
  background: #fef3c7;
  color: #a16207;
}

.status-badge.danger {
  background: #fee2e2;
  color: #b91c1c;
}

.blocked-card {
  margin-bottom: 22rpx;
  padding: 22rpx;
  display: flex;
  align-items: center;
  gap: 16rpx;
  border: 1rpx solid #fed7aa;
  border-radius: 16rpx;
  background: #fff7ed;
}

.blocked-icon {
  width: 64rpx;
  height: 64rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #ffedd5;
  color: #c2410c;
  flex-shrink: 0;
}

.blocked-body {
  flex: 1;
  min-width: 0;
}

.blocked-title {
  display: block;
  color: #9a3412;
  font-size: 27rpx;
  font-weight: 900;
}

.blocked-desc {
  display: block;
  margin-top: 6rpx;
  color: #c2410c;
  font-size: 23rpx;
  line-height: 1.4;
}

.blocked-button {
  width: 108rpx;
  height: 60rpx;
  margin: 0;
  border-radius: 16rpx;
  background: #f97316;
  color: #ffffff;
  font-size: 24rpx;
  font-weight: 800;
  flex-shrink: 0;
}

.status-list {
  display: flex;
  flex-direction: column;
  gap: 18rpx;
  margin-bottom: 22rpx;
}

.status-card {
  padding: 24rpx;
  width: 100%;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-sizing: border-box;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.metric-left {
  display: flex;
  align-items: center;
  gap: 20rpx;
  min-width: 0;
}

.metric-icon,
.message-icon {
  width: 64rpx;
  height: 64rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #ecfeff;
  color: #0f8f99;
  flex-shrink: 0;
}

.metric-label {
  display: block;
  color: #697586;
  font-size: 24rpx;
}

.metric-value-row {
  display: flex;
  align-items: baseline;
  gap: 6rpx;
  margin-top: 6rpx;
}

.metric-value {
  color: #16a34a;
  font-size: 42rpx;
  font-weight: 900;
  line-height: 1.1;
}

.metric-unit {
  color: #697586;
  font-size: 23rpx;
}

.status-update {
  color: #697586;
  font-size: 22rpx;
  text-align: center;
}

.action-list {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18rpx;
  margin-bottom: 22rpx;
}

.action-list .ux-action-button {
  min-width: 0;
  margin: 0;
  padding: 0 10rpx;
  font-size: 26rpx;
}

.message-head {
  margin-bottom: 12rpx;
}

.message-head .ux-section-title {
  margin-bottom: 0;
}

.section-link {
  color: #0f8f99;
  font-size: 24rpx;
  font-weight: 800;
}

.message-item {
  margin-top: 14rpx;
  padding: 18rpx;
  display: flex;
  gap: 14rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #f8fafc;
}

.message-item.danger {
  border-color: #fecaca;
  background: #fff1f2;
}

.message-body {
  flex: 1;
  min-width: 0;
}

.message-title {
  color: #172033;
  font-size: 25rpx;
  font-weight: 800;
}

.message-time,
.message-desc,
.inline-empty {
  color: #697586;
  font-size: 22rpx;
}

.message-desc {
  display: block;
  margin-top: 6rpx;
  line-height: 1.45;
}

.empty-card,
.inline-empty {
  margin-bottom: 22rpx;
  padding: 24rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
}

.danger {
  color: #dc2626;
}
</style>
