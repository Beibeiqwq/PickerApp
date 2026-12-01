<template>
  <UxShell title="车辆管理" active-tab="profile" show-back>
    <view class="ux-content admin-page">
      <view class="page-heading">
        <view>
          <text class="eyebrow">FLEET CONTROL</text>
          <text class="page-title">车辆管理</text>
          <text class="page-subtitle">集中维护当前客户下的全部小车</text>
        </view>
        <button class="refresh-button" @click="loadVehicles">
          <UxIcon name="refresh" :size="28" />
        </button>
      </view>

      <view class="summary-grid">
        <view class="summary-card">
          <text class="summary-label">车辆总数</text>
          <text class="summary-value">{{ vehicles.length }}</text>
          <text class="summary-note">当前客户</text>
        </view>
        <view class="summary-card online">
          <text class="summary-label">在线</text>
          <text class="summary-value">{{ onlineCount }}</text>
          <text class="summary-note">实时连接</text>
        </view>
        <view class="summary-card warning">
          <text class="summary-label">需关注</text>
          <text class="summary-value">{{ attentionCount }}</text>
          <text class="summary-note">告警或故障</text>
        </view>
      </view>

      <view class="toolbar-card">
        <view class="search-box">
          <UxIcon name="search" :size="28" />
          <input
            v-model="searchKeyword"
            class="search-input"
            confirm-type="search"
            placeholder="搜索名称、SN、车辆 ID 或备注"
            @confirm="loadVehicles"
          />
          <text v-if="searchKeyword" class="clear-search" @click="resetSearch">清除</text>
        </view>
        <button class="add-button" @click="showCreate = !showCreate">
          <UxIcon name="plus" :size="28" />
          <text>新增车辆</text>
        </button>
      </view>

      <view v-if="showCreate" class="create-card">
        <view class="section-heading">
          <view>
            <text class="section-title">新增车辆</text>
            <text class="section-note">录入后可继续配置扣费、押金和上报密钥</text>
          </view>
          <text class="close-link" @click="showCreate = false">收起</text>
        </view>
        <view class="form-grid">
          <input v-model="form.name" class="form-input" placeholder="车辆名称 *" />
          <input v-model="form.sn" class="form-input" placeholder="车辆 SN *" />
        </view>
        <input v-model="form.remark" class="form-input" placeholder="备注（可选）" />
        <button class="primary-button" :loading="saving" @click="handleCreate">
          <UxIcon name="check" :size="28" />
          <text>创建车辆</text>
        </button>
      </view>

      <view v-if="loading" class="empty-card">正在加载车辆...</view>
      <view v-else-if="vehicles.length === 0" class="empty-card">
        <UxIcon name="truck" :size="42" />
        <text>暂无车辆</text>
        <text class="empty-note">点击右上角“新增车辆”开始配置</text>
      </view>

      <view class="ux-grid-responsive">
        <view v-for="vehicle in vehicles" :key="vehicle.id" class="vehicle-card" @click="openVehicle(vehicle)">
          <view class="vehicle-main">
            <view class="vehicle-avatar"><UxIcon name="truck" :size="34" /></view>
            <view class="vehicle-copy">
              <view class="vehicle-title-row">
                <text class="vehicle-name">{{ vehicle.name || '未命名车辆' }}</text>
                <text class="status-chip" :class="statusClass(vehicle)">{{ statusText(vehicle) }}</text>
              </view>
              <text class="vehicle-sn">{{ vehicle.sn || '暂无 SN' }}</text>
              <text class="vehicle-id">ID {{ vehicle.id }}</text>
            </view>
            <UxIcon name="chevron-right" :size="34" class="arrow-icon" />
          </view>
          <view class="vehicle-meta">
            <view class="meta-item">
              <text class="meta-label">最近在线</text>
              <text class="meta-value">{{ formatTime(vehicle.last_online_at) }}</text>
            </view>
            <view class="meta-item">
              <text class="meta-label">自动扣费</text>
              <text class="meta-value" :class="billingEnabled(vehicle) ? 'success' : 'muted'">
                {{ billingEnabled(vehicle) ? '已启用' : '已停用' }}
              </text>
            </view>
            <view class="meta-item">
              <text class="meta-label">押金</text>
              <text class="meta-value">{{ depositStatusText(vehicle.deposit_status) }}</text>
            </view>
          </view>
          <view v-if="vehicle.remark" class="vehicle-remark">{{ vehicle.remark }}</view>
        </view>
      </view>

    </view>
  </UxShell>
</template>

<script setup>
import { computed, onMounted, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { createVehicle, fetchAdminVehicles } from '../../services/adminApi'

const vehicles = ref([])
const loading = ref(false)
const saving = ref(false)
const showCreate = ref(false)
const searchKeyword = ref('')
const form = ref({ name: '', sn: '', remark: '' })

const onlineCount = computed(() => vehicles.value.filter((item) => isOnline(item)).length)
const attentionCount = computed(() => vehicles.value.filter((item) => ['WARN', 'ERROR'].includes(String(item.overall_level || '').toUpperCase())).length)

onMounted(loadVehicles)

async function loadVehicles() {
  loading.value = true
  try {
    vehicles.value = await fetchAdminVehicles(searchKeyword.value)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function resetSearch() {
  searchKeyword.value = ''
  loadVehicles()
}

async function handleCreate() {
  const payload = form.value
  if (!payload.name || !payload.sn) {
    uni.showToast({ title: '车辆名称和 SN 必填', icon: 'none' })
    return
  }
  saving.value = true
  try {
    await createVehicle(payload)
    form.value = { name: '', sn: '', remark: '' }
    showCreate.value = false
    await loadVehicles()
    uni.showToast({ title: '车辆已创建', icon: 'success' })
  } catch (error) {
    uni.showToast({ title: error.message || '创建失败', icon: 'none' })
  } finally {
    saving.value = false
  }
}

function openVehicle(vehicle) {
  uni.navigateTo({ url: `/pages/admin/vehicle-detail?id=${encodeURIComponent(vehicle.id)}` })
}

function isOnline(vehicle) {
  if (!vehicle.last_online_at) return false
  return Date.now() - new Date(vehicle.last_online_at).getTime() < 30000
}

function statusText(vehicle) {
  if (!isOnline(vehicle)) return '离线'
  const level = String(vehicle.overall_level || '').toUpperCase()
  if (level === 'ERROR') return '故障'
  if (level === 'WARN') return '告警'
  return '在线'
}

function statusClass(vehicle) {
  const text = statusText(vehicle)
  return text === '在线' ? 'online' : text === '告警' ? 'warning' : text === '故障' ? 'error' : 'offline'
}

function billingEnabled(vehicle) {
  return vehicle.billing_enabled === undefined || vehicle.billing_enabled === null || Number(vehicle.billing_enabled) === 1
}

function depositStatusText(status) {
  return { paid: '已缴', unpaid: '未缴', refunded: '已退', waived: '无需押金' }[status] || '未配置'
}

function formatTime(value) {
  if (!value) return '暂无'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return '暂无'
  const pad = (number) => String(number).padStart(2, '0')
  return `${date.getMonth() + 1}/${date.getDate()} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}
</script>

<style>
.admin-page { padding: 28rpx 24rpx 48rpx; box-sizing: border-box; }
.page-heading, .section-heading, .toolbar-card, .vehicle-main, .vehicle-title-row, .vehicle-meta { display: flex; align-items: center; }
.page-heading, .section-heading, .toolbar-card, .vehicle-title-row { justify-content: space-between; }
.eyebrow { display: block; color: #0f8f99; font-size: 20rpx; font-weight: 900; letter-spacing: 2rpx; }
.page-title { display: block; margin-top: 6rpx; color: #172033; font-size: 42rpx; font-weight: 900; }
.page-subtitle { display: block; margin-top: 6rpx; color: #7b8798; font-size: 24rpx; }
.refresh-button { width: 72rpx; height: 72rpx; margin: 0; border: 1rpx solid #dce5ed; border-radius: 20rpx; background: #fff; color: #0f8f99; display: flex; align-items: center; justify-content: center; }
.summary-grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 14rpx; margin-top: 28rpx; }
.summary-card { padding: 18rpx; border: 1rpx solid #dfe8ef; border-radius: 18rpx; background: #fff; box-shadow: 0 8rpx 24rpx rgba(25, 54, 79, .05); }
.summary-card.online { background: #f0fbf7; border-color: #c8eee0; }.summary-card.warning { background: #fff9ed; border-color: #f6dfaa; }
.summary-label, .summary-note { display: block; color: #7b8798; font-size: 21rpx; }.summary-value { display: block; margin: 6rpx 0; color: #172033; font-size: 38rpx; font-weight: 900; }.summary-note { font-size: 19rpx; }
.toolbar-card { gap: 14rpx; margin-top: 24rpx; }.search-box { height: 76rpx; padding: 0 18rpx; flex: 1; display: flex; align-items: center; gap: 10rpx; border: 1rpx solid #dce5ed; border-radius: 18rpx; background: #fff; color: #7b8798; }.search-input { flex: 1; min-width: 0; color: #172033; font-size: 24rpx; }.clear-search, .close-link { color: #0f8f99; font-size: 22rpx; }.add-button, .primary-button { height: 76rpx; margin: 0; padding: 0 20rpx; border-radius: 18rpx; display: flex; align-items: center; justify-content: center; gap: 8rpx; background: #0f8f99; color: #fff; font-size: 24rpx; font-weight: 800; }.primary-button { width: 100%; margin-top: 18rpx; }
.create-card, .vehicle-card, .empty-card { margin-top: 18rpx; padding: 22rpx; border: 1rpx solid #dfe8ef; border-radius: 20rpx; background: #fff; box-shadow: 0 8rpx 24rpx rgba(25, 54, 79, .05); box-sizing: border-box; }.section-title { display: block; color: #172033; font-size: 29rpx; font-weight: 900; }.section-note { display: block; margin-top: 5rpx; color: #8b96a6; font-size: 21rpx; }.form-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 12rpx; margin-top: 18rpx; }.form-input { height: 76rpx; margin-top: 12rpx; padding: 0 18rpx; border: 1rpx solid #dce5ed; border-radius: 14rpx; background: #f8fafc; color: #172033; font-size: 24rpx; box-sizing: border-box; }.form-grid .form-input { margin-top: 0; }
.vehicle-card { transition: transform .15s; }.vehicle-main { gap: 16rpx; }.vehicle-avatar { width: 72rpx; height: 72rpx; border-radius: 18rpx; background: #e7f8f8; color: #0f8f99; display: flex; align-items: center; justify-content: center; flex-shrink: 0; }.vehicle-copy { flex: 1; min-width: 0; }.vehicle-title-row { gap: 12rpx; }.vehicle-name { overflow: hidden; color: #172033; font-size: 30rpx; font-weight: 900; text-overflow: ellipsis; white-space: nowrap; }.vehicle-sn { display: block; margin-top: 6rpx; color: #526174; font-size: 24rpx; }.vehicle-id { display: block; margin-top: 4rpx; color: #9aa5b3; font-size: 19rpx; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }.arrow-icon { color: #a2afbd; flex-shrink: 0; }.status-chip { flex-shrink: 0; padding: 7rpx 12rpx; border-radius: 999rpx; font-size: 20rpx; font-weight: 800; }.status-chip.online { background: #dcfce7; color: #15803d; }.status-chip.warning { background: #fef3c7; color: #a16207; }.status-chip.error { background: #fee2e2; color: #b91c1c; }.status-chip.offline { background: #eef2f6; color: #66758a; }
.vehicle-meta { gap: 12rpx; margin-top: 20rpx; padding-top: 18rpx; border-top: 1rpx solid #edf1f5; }.meta-item { flex: 1; min-width: 0; }.meta-label, .meta-value { display: block; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }.meta-label { color: #8b96a6; font-size: 20rpx; }.meta-value { margin-top: 5rpx; color: #344054; font-size: 22rpx; font-weight: 800; }.meta-value.success { color: #16805b; }.meta-value.muted { color: #98a2b3; }.vehicle-remark { margin-top: 16rpx; padding: 12rpx 14rpx; border-radius: 12rpx; background: #f8fafc; color: #697586; font-size: 21rpx; }
.empty-card { min-height: 190rpx; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 8rpx; color: #97a3b2; font-size: 25rpx; }.empty-note { color: #b0b9c4; font-size: 21rpx; }
</style>
