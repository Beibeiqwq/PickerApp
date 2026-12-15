<template>
  <UxShell title="小车故障详情" active-tab="message" show-back>
    <view class="ux-content fault-content">
      <view v-if="loading" class="empty-state">正在加载故障记录…</view>
      <view v-else-if="faults.length === 0" class="empty-state">暂无故障记录</view>

      <view class="ux-grid-two">
        <view v-for="item in faults" :key="item.id" class="fault-detail">
          <view class="fault-summary">
            <view class="fault-summary-head">
              <view class="fault-title-block">
                <text class="fault-title">{{ item.title }}</text>
                <text class="fault-vehicle">{{ item.vehicleName }} {{ item.vehicleSn || '' }}</text>
              </view>
              <text class="fault-level" :class="item.level">{{ levelText(item.level) }}</text>
            </view>
            <view class="summary-row">
              <text class="summary-label">处理状态</text>
              <text class="status-value" :class="item.status">{{ statusText(item.status) }}</text>
            </view>
            <view class="summary-row">
              <text class="summary-label">发生时间</text>
              <text class="summary-value">{{ formatTime(item.createdAt) }}</text>
            </view>
            <view v-if="item.resolvedAt" class="summary-row">
              <text class="summary-label">解决时间</text>
              <text class="summary-value">{{ formatTime(item.resolvedAt) }}</text>
            </view>
          </view>

          <view class="detail-section">
            <view class="section-title-row">
              <UxIcon name="alert" :size="28" />
              <text class="section-title">故障明细</text>
            </view>
            <view v-for="group in faultDetails[item.id].groups" :key="group.status" class="fault-group">
              <text class="fault-group-status">{{ group.status }}</text>
              <view class="fault-group-parts">
                <text v-for="name in group.names" :key="name" class="fault-group-part">{{ name }}</text>
              </view>
            </view>
            <text v-if="faultDetails[item.id].note || !faultDetails[item.id].groups.length" class="section-content">
              {{ faultDetails[item.id].note || '暂无故障描述' }}
            </text>
          </view>

          <view v-if="item.status !== 'resolved'" class="detail-section">
            <view class="section-title-row solution">
              <UxIcon name="info" :size="28" />
              <text class="section-title">处理建议</text>
            </view>
            <text class="section-content">先停止小车运行并确认现场安全。故障持续时，联系管理员处理。</text>
          </view>

          <view class="fault-actions">
            <button
              v-if="!adminMode && item.status !== 'resolved'"
              class="action-button contact-button"
              :disabled="item.supportRequested"
              :loading="supportingFaultId === item.id"
              @click="confirmSupport(item)"
            >
              <UxIcon name="message" :size="26" />
              <text>{{ item.supportRequested ? '已联系，等待管理员处理' : '联系客服' }}</text>
            </button>
            <button
              v-if="adminMode && item.status === 'open'"
              class="action-button processing-button"
              :loading="updatingFaultId === item.id"
              @click="handleAdminStatus(item, 'processing')"
            >
              开始处理
            </button>
            <button
              v-if="adminMode && item.status !== 'resolved'"
              class="action-button resolve-button"
              :loading="updatingFaultId === item.id"
              @click="confirmResolve(item)"
            >
              <UxIcon name="check" :size="26" />
              <text>标记已解决</text>
            </button>
            <button class="action-button back-button" @click="goMessages">返回消息中心</button>
          </view>
        </view>
      </view>

    </view>
  </UxShell>
</template>

<script setup>
import { computed, onMounted, ref } from 'vue'
import { onLoad } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute } from '../../data/uxbox'
import { getCurrentUser } from '../../stores/session'
import { updateAdminFaultStatus } from '../../services/adminApi'
import { fetchFault, fetchFaults, requestFaultSupport } from '../../services/businessApi'
import { groupFaultDescription } from '../../utils/status'

const id = ref('')
const vehicleId = ref('')
const faults = ref([])
const faultDetails = computed(() => Object.fromEntries(
  faults.value.map(({ id, description }) => [id, groupFaultDescription(description)])
))
const loading = ref(false)
const supportingFaultId = ref('')
const updatingFaultId = ref('')
const adminMode = computed(() => getCurrentUser()?.role === 'admin')

onLoad((options) => {
  id.value = options.id || ''
  vehicleId.value = options.vehicleId || ''
})

onMounted(loadFaults)

async function loadFaults() {
  loading.value = true
  try {
    if (id.value) {
      faults.value = [await fetchFault(id.value)]
    } else {
      faults.value = await fetchFaults(vehicleId.value)
    }
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function confirmSupport(item) {
  if (item.supportRequested || supportingFaultId.value) return
  uni.showModal({
    title: '联系客服',
    content: '将向管理员发送故障处理请求。',
    success: (result) => {
      if (result.confirm) handleSupport(item)
    }
  })
}

async function handleSupport(item) {
  supportingFaultId.value = item.id
  try {
    await requestFaultSupport(item.id)
    item.supportRequested = true
    uni.showToast({ title: '已通知管理员', icon: 'success' })
  } catch (error) {
    uni.showToast({ title: error.message || '联系失败', icon: 'none' })
  } finally {
    supportingFaultId.value = ''
  }
}

async function handleAdminStatus(item, status) {
  if (updatingFaultId.value) return
  updatingFaultId.value = item.id
  try {
    const updated = await updateAdminFaultStatus(item.id, status)
    Object.assign(item, updated || {})
    uni.showToast({ title: status === 'resolved' ? '故障已解决' : '已开始处理', icon: 'success' })
  } catch (error) {
    uni.showToast({ title: error.message || '更新失败', icon: 'none' })
  } finally {
    updatingFaultId.value = ''
  }
}

function confirmResolve(item) {
  uni.showModal({
    title: '标记已解决',
    content: '请确认故障已经处理完成。设备仍异常时，后续上报将重新生成故障。',
    success: (result) => {
      if (result.confirm) handleAdminStatus(item, 'resolved')
    }
  })
}

function goMessages() {
  uni.reLaunch({ url: getUxRoute('picker_robot_message_center') })
}

function levelText(level) {
  return level === 'danger' ? '故障' : '告警'
}

function statusText(status) {
  const map = {
    open: '待处理',
    processing: '处理中',
    resolved: '已解决'
  }
  return map[status] || '未知'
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
.fault-content {
  width: 100%;
  margin: 0 auto;
  box-sizing: border-box;
}

.empty-state,
.fault-summary,
.detail-section {
  margin-bottom: 20rpx;
  padding: 24rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-sizing: border-box;
}

.empty-state {
  color: #697586;
  font-size: 26rpx;
  text-align: center;
}

.fault-detail {
  display: flex;
  flex-direction: column;
  padding: 24rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #fff;
  box-sizing: border-box;
}

.fault-detail .detail-section {
  padding: 18rpx 20rpx;
  border: 0;
  background: #f8fafc;
}

.fault-summary {
  border-color: #fecaca;
  background: #fffafa;
}

.fault-summary-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 18rpx;
  margin-bottom: 18rpx;
}

.fault-title-block {
  flex: 1;
  min-width: 0;
}

.fault-title,
.fault-vehicle,
.section-content {
  display: block;
  overflow-wrap: anywhere;
}

.fault-title {
  color: #b91c1c;
  font-size: 31rpx;
  font-weight: 900;
  line-height: 1.3;
}

.fault-vehicle {
  margin-top: 7rpx;
  color: #697586;
  font-size: 23rpx;
  word-break: break-all;
}

.fault-level {
  flex-shrink: 0;
  padding: 8rpx 14rpx;
  border-radius: 999rpx;
  background: #fef3c7;
  color: #a16207;
  font-size: 22rpx;
  font-weight: 800;
}

.fault-level.danger {
  background: #fee2e2;
  color: #b91c1c;
}

.summary-row {
  min-height: 54rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
  border-top: 1rpx solid #fee2e2;
}

.summary-label {
  color: #697586;
  font-size: 23rpx;
}

.summary-value,
.status-value {
  color: #334155;
  font-size: 23rpx;
  font-weight: 800;
  text-align: right;
}

.status-value.open {
  color: #b91c1c;
}

.status-value.processing {
  color: #a16207;
}

.status-value.resolved {
  color: #15803d;
}

.section-title-row {
  display: flex;
  align-items: center;
  gap: 10rpx;
  color: #b91c1c;
}

.section-title-row.solution {
  color: #0f8f99;
}

.section-title {
  color: #172033;
  font-size: 27rpx;
  font-weight: 900;
}

.section-content {
  margin-top: 14rpx;
  color: #475569;
  font-size: 24rpx;
  line-height: 1.55;
}

.fault-group {
  display: grid;
  grid-template-columns: minmax(0, 2fr) minmax(0, 3fr);
  align-items: baseline;
  gap: 16rpx;
  margin-top: 12rpx;
  padding-top: 12rpx;
  border-top: 1rpx solid #e2e8f0;
  font-size: 24rpx;
  line-height: 1.5;
}

.fault-group-status {
  color: #172033;
  font-weight: 700;
  overflow-wrap: anywhere;
}

.fault-group-parts {
  display: flex;
  flex-wrap: wrap;
  gap: 2rpx 14rpx;
  color: #475569;
}

.fault-group-part {
  white-space: nowrap;
}

.fault-actions {
  display: grid;
  grid-template-columns: minmax(0, 1fr);
  gap: 14rpx;
  margin-top: auto;
}

.action-button {
  width: 100%;
  min-height: 80rpx;
  margin: 0;
  padding: 0 20rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10rpx;
  border-radius: 16rpx;
  font-size: 27rpx;
  font-weight: 900;
  line-height: 1.2;
  box-sizing: border-box;
}

.contact-button,
.processing-button {
  border: 1rpx solid #0f8f99;
  background: #ffffff;
  color: #0f8f99;
}

.resolve-button {
  background: #0f8f99;
  color: #ffffff;
}

.back-button {
  border: 1rpx solid #cbd5e1;
  background: #ffffff;
  color: #334155;
}
</style>
