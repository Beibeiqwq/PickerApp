<template>
  <UxShell :title="pageTitle" show-back>
    <view class="ux-content">
      <template v-if="henhouseId">
        <view class="ux-card">
          <view class="section-title-row">
            <UxIcon name="bot" :size="34" />
            <text class="ux-section-title">选择已有小车</text>
          </view>
          <text class="ux-section-desc">只展示当前账号名下、尚未加入任何鸡房的小车。</text>

          <view class="target-card">
            <view class="target-label">
              <UxIcon name="house" :size="26" />
              <text>加入鸡房</text>
            </view>
            <text class="target-value">{{ henhouseName || henhouseId }}</text>
          </view>

          <button class="ux-action-button ghost" :loading="loading" @click="loadSelectableVehicles">
            <UxIcon name="activity" :size="30" />
            <text>刷新可选小车</text>
          </button>
        </view>

        <view v-if="loading" class="empty-card">正在加载可加入小车...</view>
        <view v-else-if="vehicles.length === 0" class="empty-card">
          暂无可加入的小车，请先在小车列表绑定或联系管理员分配
        </view>

        <view class="ux-grid-responsive">
          <view v-for="item in vehicles" :key="item.id" class="robot-card">
            <view class="robot-top">
              <image class="robot-avatar" :src="robotImage(item)" mode="aspectFill" />
              <view class="robot-main">
                <view class="robot-title-row">
                  <text class="robot-title">{{ item.name || item.sn || '未命名小车' }}</text>
                  <text class="status-badge" :class="statusClass(item)">{{ statusText(item) }}</text>
                </view>
                <text class="robot-subtitle">SN：{{ item.sn || '-' }}</text>
                <VehicleId v-if="item.bindingCode" :vehicle-id="item.bindingCode" label="绑定码" />
              </view>
            </view>

            <view class="robot-meta-grid">
              <view class="meta-card">
                <UxIcon name="battery" :size="28" />
                <text class="meta-value" :class="batteryClass(item.batteryPercent)">{{ batteryText(item.batteryPercent) }}</text>
                <text class="meta-label">电量</text>
              </view>
              <view class="meta-card">
                <UxIcon name="activity" :size="28" />
                <text class="meta-value">{{ faultText(item.overallLevel) }}</text>
                <text class="meta-label">状态</text>
              </view>
              <view class="meta-card">
                <UxIcon name="info" :size="28" />
                <text class="meta-value small">{{ formatTime(item.updatedAt) }}</text>
                <text class="meta-label">更新</text>
              </view>
            </view>

            <view v-if="item.userRemark" class="remark-line">
              <UxIcon name="note" :size="24" />
              <text>{{ item.userRemark }}</text>
            </view>

            <view class="robot-card-footer">
              <button
                class="add-button"
                :loading="submittingId === item.id"
                :disabled="Boolean(submittingId)"
                @click="handleAddToHenhouse(item)"
              >
                <UxIcon name="plus" :size="28" />
                <text>加入当前鸡房</text>
              </button>
            </view>
          </view>
        </view>

      </template>

      <view v-else-if="featuresFailed" class="ux-card">
        <text class="ux-section-desc">无法读取车辆绑定状态</text>
        <button class="ux-action-button ghost" @click="refreshCustomerFeatures">重试</button>
      </view>
      <view v-else-if="!features?.selfVehicleBinding" class="ux-card">
        <text>{{ features ? '车辆自助绑定已关闭，请联系管理员分配车辆' : '正在读取车辆绑定状态…' }}</text>
      </view>
      <template v-else>
        <view class="ux-card">
          <view class="section-title-row">
            <UxIcon name="bot" :size="34" />
            <text class="ux-section-title">小车信息</text>
          </view>
          <text class="ux-section-desc">输入管理员发放的绑定码，将小车绑定到当前账号。</text>

          <view class="ux-field">
            <view class="ux-label">
              <UxIcon name="hash" :size="28" />
              <text>绑定码</text>
            </view>
            <input
              v-model="bindingCode"
              class="ux-input"
              placeholder="请输入绑定码"
              confirm-type="done"
              @confirm="handleBind"
            />
          </view>
          <view v-if="features.selfLeaseEditing" class="ux-field">
            <view class="ux-label">
              <UxIcon name="activity" :size="28" />
              <text>租赁截止</text>
            </view>
            <picker mode="date" :value="leaseExpiresDate" @change="onLeaseDateChange">
              <view class="date-picker-field">
                <text>{{ leaseExpiresDate || '长期租赁，可后续修改' }}</text>
              </view>
            </picker>
          </view>
          <button v-if="features.selfLeaseEditing && leaseExpiresDate" class="clear-date-button" @click="clearLeaseDate">
            清除截止日期
          </button>
          <button class="ux-action-button" :loading="binding" @click="handleBind">
            <UxIcon name="plus" :size="30" />
            <text>确认绑定</text>
          </button>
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
import { addHenhouseVehicle, payVehicleDeposit } from '../../services/businessApi'
import { bindVehicleByCode, fetchVehicles } from '../../services/vehicleApi'

const { features, featuresFailed, refreshCustomerFeatures } = useCustomerFeatures()
const bindingCode = ref('')
const leaseExpiresDate = ref('')
const henhouseId = ref('')
const henhouseName = ref('')
const vehicles = ref([])
const loading = ref(false)
const binding = ref(false)
const submittingId = ref('')

const pageTitle = computed(() => henhouseId.value ? '选择已有小车' : '添加捡蛋小车')

onLoad((options) => {
  henhouseId.value = options.henhouseId || ''
  henhouseName.value = decodeURIComponent(options.henhouseName || '')
})

onShow(() => {
  if (henhouseId.value) {
    loadSelectableVehicles()
  }
})

async function loadSelectableVehicles() {
  if (!henhouseId.value) return

  loading.value = true
  try {
    const result = await fetchVehicles({ unassigned: true })
    vehicles.value = result.items || []
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

async function handleAddToHenhouse(item) {
  if (!item?.id || submittingId.value) return

  submittingId.value = item.id
  try {
    await addHenhouseVehicle(henhouseId.value, item.id)
    uni.showToast({ title: '已加入鸡房', icon: 'success' })
    uni.redirectTo({ url: `${getUxRoute('henhouse_details')}?id=${henhouseId.value}` })
  } catch (error) {
    uni.showToast({ title: error.message || '加入失败', icon: 'none' })
  } finally {
    submittingId.value = ''
  }
}

async function handleBind() {
  if (binding.value || !features.value?.selfVehicleBinding) return
  const code = bindingCode.value.trim()
  if (!code) {
    uni.showToast({ title: '请输入绑定码', icon: 'none' })
    return
  }

  binding.value = true
  try {
    const result = await bindVehicleByCode(code, features.value?.selfLeaseEditing ? leaseExpiresDate.value : undefined)
    handleBindSuccess(result.vehicle)
  } catch (error) {
    if (error.statusCode === 403) void refreshCustomerFeatures()
    uni.showToast({ title: error.message || '绑定失败', icon: 'none' })
  } finally {
    binding.value = false
  }
}

function handleBindSuccess(vehicle) {
  const detailUrl = `${getUxRoute('picker_robot_details')}?vehicleId=${encodeURIComponent(vehicle.id)}&name=${encodeURIComponent(vehicle.name || vehicle.sn || '小车')}`
  if (!vehicle.depositBlocked) {
    uni.showToast({ title: '绑定成功', icon: 'success' })
    uni.redirectTo({ url: detailUrl })
    return
  }

  uni.showModal({
    title: '绑定成功，需缴纳押金',
    content: `该小车需缴纳押金 ¥${moneyText(vehicle.depositPendingCents || vehicle.depositAmountCents)}，缴纳后才会开始扣费并允许使用。`,
    confirmText: '缴纳押金',
    cancelText: '稍后处理',
    confirmColor: '#0f8f99',
    success: async (res) => {
      if (!res.confirm) {
        uni.redirectTo({ url: detailUrl })
        return
      }

      try {
        await payVehicleDeposit(vehicle.id)
        uni.showToast({ title: '押金已缴纳', icon: 'success' })
      } catch (error) {
        uni.showToast({ title: error.message || '缴纳失败', icon: 'none' })
      } finally {
        uni.redirectTo({ url: detailUrl })
      }
    }
  })
}

function robotImage(item) {
  return getUxRobotImage(item)
}

function statusText(item) {
  if (!item.online) return '离线'
  const level = String(item.overallLevel || '').toUpperCase()
  if (level === 'ERROR') return '故障'
  if (level === 'WARN') return '告警'
  if (level === 'OK') return '在线'
  return '在线'
}

function statusClass(item) {
  const level = String(item.overallLevel || '').toUpperCase()
  if (level === 'ERROR') return 'danger'
  if (level === 'WARN') return 'warn'
  return item.online ? 'ok' : 'unknown'
}

function batteryClass(value) {
  if (typeof value !== 'number') return 'unknown'
  if (value < 20) return 'danger'
  if (value < 50) return 'warn'
  return 'ok'
}

function batteryText(value) {
  return typeof value === 'number' && !Number.isNaN(value) ? `${value.toFixed(1)}%` : '-'
}

function faultText(level) {
  const normalized = String(level || '').toUpperCase()
  if (normalized === 'OK') return '正常'
  if (normalized === 'WARN') return '告警'
  if (normalized === 'ERROR') return '故障'
  return '未知'
}

function formatTime(value) {
  if (!value) return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return '-'
  const pad = (num) => String(num).padStart(2, '0')
  return `${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}

function onLeaseDateChange(event) {
  leaseExpiresDate.value = event.detail.value || ''
}

function clearLeaseDate() {
  leaseExpiresDate.value = ''
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}
</script>

<style scoped>
.section-title-row {
  display: flex;
  align-items: center;
  gap: 10rpx;
  color: #0f8f99;
}

.section-title-row .ux-section-title {
  margin-bottom: 0;
}

.target-card {
  margin-bottom: 18rpx;
  padding: 18rpx 20rpx;
  border: 1rpx solid #ccfbf1;
  border-radius: 16rpx;
  background: #f0fdfa;
}

.target-label {
  display: flex;
  align-items: center;
  gap: 8rpx;
  color: #0f766e;
  font-size: 23rpx;
  font-weight: 700;
}

.target-value {
  display: block;
  margin-top: 6rpx;
  color: #172033;
  font-size: 28rpx;
  font-weight: 900;
  word-break: break-all;
}

.date-picker-field {
  min-height: 86rpx;
  padding: 0 20rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  background: #f8fafc;
  color: #172033;
  font-size: 28rpx;
  box-sizing: border-box;
}

.clear-date-button {
  height: 68rpx;
  margin: -4rpx 0 18rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  background: #ffffff;
  color: #64748b;
  line-height: 68rpx;
  font-size: 24rpx;
  font-weight: 800;
}

.robot-card,
.empty-card {
  padding: 24rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
}

.robot-card {
  display: flex;
  flex-direction: column;
}

.empty-card {
  margin-bottom: 22rpx;
  color: #697586;
  font-size: 26rpx;
  line-height: 1.5;
}

.robot-top {
  display: flex;
  align-items: center;
  gap: 18rpx;
}

.robot-avatar {
  width: 128rpx;
  height: 128rpx;
  border-radius: 16rpx;
  display: block;
  overflow: hidden;
  flex-shrink: 0;
  background: #ecfeff;
  color: #0f8f99;
}

.robot-main {
  flex: 1;
  min-width: 0;
}

.robot-title-row {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12rpx;
}

.robot-title,
.robot-subtitle {
  display: block;
}

.robot-title {
  color: #172033;
  font-size: 28rpx;
  font-weight: 900;
  line-height: 1.25;
  word-break: break-all;
}

.robot-subtitle {
  margin-top: 8rpx;
  color: #697586;
  font-size: 23rpx;
  line-height: 1.45;
  word-break: break-all;
}

.status-badge {
  flex-shrink: 0;
  padding: 8rpx 14rpx;
  border-radius: 999rpx;
  font-size: 22rpx;
  font-weight: 900;
}

.status-badge.ok {
  background: #dcfce7;
  color: #15803d;
}

.status-badge.warn {
  background: #fef3c7;
  color: #a16207;
}

.status-badge.danger {
  background: #fee2e2;
  color: #b91c1c;
}

.status-badge.unknown {
  background: #f1f5f9;
  color: #64748b;
}

.robot-meta-grid {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 14rpx;
  margin-top: 22rpx;
}

.meta-card {
  min-height: 104rpx;
  padding: 14rpx 8rpx;
  border-radius: 16rpx;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  background: #f8fafc;
  color: #0f8f99;
  box-sizing: border-box;
}

.meta-value {
  display: block;
  margin-top: 8rpx;
  color: #172033;
  font-size: 25rpx;
  font-weight: 900;
  line-height: 1.1;
}

.meta-value.small {
  text-align: center;
  font-size: 21rpx;
}

.meta-value.ok {
  color: #16a34a;
}

.meta-value.warn {
  color: #ea580c;
}

.meta-value.danger {
  color: #dc2626;
}

.meta-value.unknown {
  color: #64748b;
}

.meta-label {
  display: block;
  margin-top: 6rpx;
  color: #697586;
  font-size: 21rpx;
}

.remark-line {
  margin-top: 18rpx;
  padding: 16rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: flex-start;
  gap: 8rpx;
  background: #f8fafc;
  color: #697586;
  font-size: 23rpx;
  line-height: 1.45;
  overflow-wrap: anywhere;
}

.robot-card-footer {
  margin-top: auto;
  padding-top: 22rpx;
}

.add-button {
  width: 100%;
  min-height: 76rpx;
  margin: 0;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10rpx;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
  font-size: 26rpx;
  font-weight: 900;
}
</style>
