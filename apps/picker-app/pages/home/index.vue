<template>
  <UxShell :title="adminMode ? '管理首页' : '首页概览'" active-tab="home" right-icon="settings" @right-click="goSettings">
    <view class="home-hero" :class="{ 'home-hero-admin': adminMode }">
      <image class="home-hero-image" :src="UX_IMAGES.homeHero" mode="aspectFill" />
      <view class="home-hero-mask"></view>
      <view class="home-hero-content">
        <view>
          <text class="home-welcome">欢迎回来</text>
          <text class="home-name">{{ displayName }}</text>
          <text class="home-role">当前身份：{{ adminMode ? '管理员' : '普通用户' }}</text>
        </view>
        <view class="balance-panel">
          <view>
            <text class="balance-label">账户余额</text>
            <text class="balance-value">¥{{ moneyText(balanceCents) }}</text>
          </view>
          <view class="balance-actions">
            <button class="small-button ghost" @click="goAccount">查看详情</button>
            <button v-if="features?.simulatedRecharge" class="small-button" @click="goRecharge">充值</button>
          </view>
        </view>
      </view>
    </view>

    <view class="ux-content">
      <view class="home-overview">
        <HomeOverview
          :title="adminMode ? '运营概览' : '鸡房与小车概览'"
          :cards="overviewCards"
          :vehicle-stats="vehicleStats"
          :loading="loading"
          :failed="overviewLoadFailed"
          @refresh="loadHomeData"
          @navigate="goPage"
        />
      </view>

      <text class="ux-section-title">快捷功能</text>
      <view class="quick-list" :class="adminMode ? 'ux-grid-responsive' : 'ux-grid-two'">
        <view v-for="item in quickActions" :key="item.title" class="quick-card" @click="goPage(item.pageId)">
          <view class="quick-icon">
            <UxIcon :name="item.icon" :size="42" />
          </view>
          <view class="quick-body">
            <text class="ux-card-title">{{ item.title }}</text>
            <text class="ux-card-desc">{{ item.desc }}</text>
          </view>
          <UxIcon class="quick-arrow" name="chevron-right" :size="34" />
        </view>
      </view>

      <template v-if="adminMode">
        <view class="ux-between section-row">
          <text class="ux-section-title">小车概览</text>
          <text class="section-link" @click="goPage('admin_vehicles')">查看全部</text>
        </view>

        <view v-if="loading" class="empty-card">正在加载后端数据...</view>
        <view v-else-if="vehicles.length === 0" class="empty-card">暂无后端小车数据</view>
        <view v-else class="ux-grid-responsive">
          <view
            v-for="item in vehicles.slice(0, 3)"
            :key="item.id"
            class="ux-list-card ux-row home-preview-card"
            @click="goVehicle(item)"
          >
            <image class="preview-avatar" :src="robotImage(item)" mode="aspectFill" />
            <view class="ux-list-body home-preview-body">
              <text class="ux-card-title">{{ item.name || item.sn || item.id }}</text>
              <text class="ux-card-desc">{{ item.sn || item.id }}</text>
              <view class="ux-badge-row">
                <text class="ux-badge vehicle-status-badge" :class="vehicleStatusClass(item)">
                  {{ vehicleStatusText(item) }}
                </text>
                <text class="ux-badge">{{ batteryText(item.batteryPercent) }}</text>
              </view>
            </view>
            <UxIcon class="quick-arrow" name="chevron-right" :size="34" />
          </view>
        </view>
      </template>

      <template v-else>
        <view class="ux-between section-row">
          <text class="ux-section-title">我的鸡房</text>
          <text class="section-link" @click="goPage('henhouse_management')">查看全部</text>
        </view>

        <view v-if="loading" class="empty-card">正在加载后端数据...</view>
        <view v-else-if="!henhouses" class="empty-card">鸡房数据加载失败，请刷新重试</view>
        <view v-else-if="henhouses.length === 0" class="empty-card">暂无鸡房数据</view>
        <view v-else class="ux-grid-responsive">
          <view
            v-for="item in henhouses.slice(0, 3)"
            :key="item.id"
            class="ux-list-card ux-row home-preview-card"
            @click="goHenhouse(item)"
          >
            <image class="preview-avatar" :src="henhouseImage(item)" mode="aspectFill" />
            <view class="ux-list-body home-preview-body">
              <text class="ux-card-title">{{ item.name || '未命名鸡房' }}</text>
              <text class="ux-card-desc">{{ item.location || '未填写位置' }}</text>
              <view class="ux-badge-row">
                <text class="ux-badge">{{ item.robotCount || 0 }} 台小车</text>
              </view>
            </view>
            <UxIcon class="quick-arrow" name="chevron-right" :size="34" />
          </view>
        </view>

        <button class="add-henhouse-button ux-content-action" @click="goPage('add_henhouse')">
          <UxIcon name="plus" :size="30" />
          <text>添加新鸡房</text>
        </button>
      </template>
    </view>
  </UxShell>
</template>

<script setup>
import { useCustomerFeatures } from '../../stores/features'
import { computed, ref } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import HomeOverview from '../../components/uxbox/HomeOverview.vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import {
  UX_ADMIN_FUNCTIONS,
  UX_IMAGES,
  getUxRobotImage,
  getUxRoute,
  getUxWarehouseImage
} from '../../data/uxbox'
import { getCurrentUser } from '../../stores/session'
import { fetchAdminDashboard, fetchAdminVehicles } from '../../services/adminApi'
import { fetchHenhouses } from '../../services/businessApi'
import { fetchProfile } from '../../services/profileApi'
import { fetchVehicles } from '../../services/vehicleApi'
import { adminMoney } from '../../utils/adminDisplay'
import { adminVehicleStats } from '../../utils/adminVehicle'

const { features } = useCustomerFeatures()
const balanceCents = ref(0)
const profile = ref(getCurrentUser() || {})
const vehicles = ref([])
const vehicleStats = ref(null)
const adminSummary = ref(null)
const overviewLoadFailed = ref(false)
const henhouses = ref(null)
const loading = ref(false)
const displayName = computed(() => profile.value?.displayName || profile.value?.username || '用户')
const adminMode = computed(() => profile.value?.role === 'admin')
const overviewCards = computed(() => {
  const total = vehicleStats.value?.total
  if (adminMode.value) {
    const summary = adminSummary.value
    return [
      { label: '活跃账号', value: summary?.activeUserCount, pageId: 'admin_users', icon: 'user' },
      { label: '车辆总数', value: total, pageId: 'admin_vehicles', icon: 'truck', showOnline: true },
      { label: '累计充值', value: summary ? `¥${adminMoney(summary.totalRechargeCents)}` : null, pageId: 'admin_transactions', icon: 'wallet' },
      { label: '待退押审核', value: summary?.pendingRefundCount, pageId: 'admin_deposit_refunds', icon: 'check' }
    ]
  }

  const unassigned = vehicleStats.value
    ? vehicles.value.filter((vehicle) => !vehicle.henhouseId).length
    : null
  const needsAttention = vehicleStats.value
    ? vehicles.value.filter((vehicle) =>
        ['WARN', 'ERROR'].includes(vehicle.overallLevel) || vehicle.billingBlocked || vehicle.depositBlocked
      ).length
    : null
  return [
    { label: '鸡房总数', value: henhouses.value?.length, pageId: 'henhouse_management', icon: 'house' },
    { label: '绑定小车', value: total, pageId: 'picker_robot_list', icon: 'bot', showOnline: true },
    { label: '未加入鸡房的小车', value: unassigned, pageId: 'picker_robot_list', icon: 'location' },
    { label: '需关注小车', value: needsAttention, pageId: 'picker_robot_list', icon: 'alert' }
  ]
})
const quickActions = computed(() => {
  if (adminMode.value) {
    return UX_ADMIN_FUNCTIONS
  }

  return [
    { title: '鸡房管理', desc: '查看和管理所有鸡房与小车', pageId: 'henhouse_management', icon: 'house' },
    { title: '小车管理', desc: '查看已绑定小车、押金和租赁状态', pageId: 'picker_robot_list', icon: 'bot' },
    { title: '我的账户', desc: '余额查询及充值', pageId: 'account_balance', icon: 'wallet' },
    { title: '小车消息', desc: '实时故障和服务提醒', pageId: 'picker_robot_message_center', icon: 'message' }
  ]
})

onShow(loadHomeData)

async function loadHomeData() {
  if (loading.value) return
  loading.value = true
  overviewLoadFailed.value = false
  try {
    const profileData = await fetchProfile()
    profile.value = profileData || profile.value
    balanceCents.value = Number(profileData?.balanceCents || 0)

    if (adminMode.value) {
      const [summaryResult, vehicleResult] = await Promise.allSettled([fetchAdminDashboard(), fetchAdminVehicles()])
      adminSummary.value = summaryResult.status === 'fulfilled' ? summaryResult.value : null
      const allVehicles = vehicleResult.status === 'fulfilled' ? vehicleResult.value : null
      vehicleStats.value = allVehicles ? adminVehicleStats(allVehicles) : null
      vehicles.value = allVehicles?.filter((vehicle) => vehicle.status !== 'disabled') || []
      overviewLoadFailed.value = summaryResult.status === 'rejected' || vehicleResult.status === 'rejected'
      henhouses.value = null
    } else {
      const [henhouseResult, vehicleResult] = await Promise.allSettled([fetchHenhouses(), fetchVehicles()])
      henhouses.value = henhouseResult.status === 'fulfilled' ? henhouseResult.value.items : null
      const vehicleData = vehicleResult.status === 'fulfilled' ? vehicleResult.value : null
      vehicleStats.value = vehicleData?.stats || null
      vehicles.value = vehicleData?.items || []
      overviewLoadFailed.value = henhouseResult.status === 'rejected' || vehicleResult.status === 'rejected'
    }
  } catch (error) {
    overviewLoadFailed.value = true
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

function batteryText(value) {
  return typeof value === 'number' ? `${value.toFixed(1)}%` : '-'
}

function vehicleStatusText(vehicle) {
  const level = String(vehicle.overallLevel || '').toUpperCase()
  if (level === 'ERROR') return '故障'
  if (level === 'WARN') return '告警'
  return vehicle.online ? '在线' : '离线'
}

function vehicleStatusClass(vehicle) {
  const level = String(vehicle.overallLevel || '').toUpperCase()
  if (level === 'ERROR') return 'error'
  if (level === 'WARN') return 'warning'
  return vehicle.online ? 'online' : 'offline'
}

function goPage(pageId) {
  uni.navigateTo({ url: getUxRoute(pageId) })
}

function goVehicle(vehicle) {
  uni.navigateTo({ url: `${getUxRoute('picker_robot_details')}?vehicleId=${vehicle.id}&name=${encodeURIComponent(vehicle.name || vehicle.sn || vehicle.id)}` })
}

function goHenhouse(item) {
  uni.navigateTo({ url: `${getUxRoute('henhouse_details')}?id=${item.id}` })
}

function robotImage(item) {
  return getUxRobotImage(item)
}

function henhouseImage(item) {
  return getUxWarehouseImage(item)
}

function goAccount() {
  goPage('account_balance')
}

function goRecharge() {
  goPage('top_up_account')
}

function goSettings() {
  goPage('settings_page')
}
</script>

<style scoped>
.home-hero {
  position: relative;
  height: 456rpx;
  overflow: hidden;
}

.home-hero.home-hero-admin {
  height: auto;
}

.home-overview {
  margin-bottom: 24px;
}

.home-hero-image,
.home-hero-mask {
  position: absolute;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  width: 100%;
  height: 100%;
}

.home-hero-mask {
  background: rgba(0, 0, 0, 0.32);
}

.home-hero-content {
  position: relative;
  z-index: 2;
  height: 100%;
  padding: 36rpx;
  display: flex;
  flex-direction: column;
  justify-content: space-between;
  color: #ffffff;
  box-sizing: border-box;
}

.home-hero-admin .home-hero-content {
  min-height: 172px;
  height: auto;
  gap: 16px;
}

.home-hero-admin .balance-panel {
  flex-wrap: wrap;
}

.home-welcome,
.balance-label {
  display: block;
  font-size: 24rpx;
  opacity: 0.9;
}

.home-name {
  display: block;
  margin-top: 8rpx;
  font-size: 46rpx;
  font-weight: 900;
}

.home-role {
  display: inline-flex;
  margin-top: 12rpx;
  padding: 7rpx 14rpx;
  border: 1rpx solid rgba(255, 255, 255, 0.55);
  border-radius: 999rpx;
  background: rgba(15, 23, 42, 0.34);
  color: #ffffff;
  font-size: 21rpx;
  font-weight: 800;
  line-height: 1;
}

.balance-panel {
  padding: 24rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18rpx;
  border-radius: 16rpx;
  background: rgba(255, 255, 255, 0.94);
  color: #172033;
  box-shadow: 0 14rpx 36rpx rgba(15, 23, 42, 0.16);
}

.balance-value {
  display: block;
  margin-top: 6rpx;
  color: #0f8f99;
  font-size: 40rpx;
  font-weight: 900;
}

.balance-actions {
  display: flex;
  gap: 12rpx;
}

.small-button {
  min-width: 118rpx;
  height: 64rpx;
  padding: 0 18rpx;
  margin: 0;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
  font-size: 24rpx;
  font-weight: 800;
  line-height: 1;
  white-space: nowrap;
  box-sizing: border-box;
}

.small-button.ghost {
  border: 1rpx solid #d7dee8;
  background: #ffffff;
  color: #172033;
}

.quick-list {
  margin-bottom: 32rpx;
}

.quick-card {
  padding: 24rpx;
  display: flex;
  align-items: center;
  gap: 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.quick-icon,
.preview-avatar {
  width: 76rpx;
  height: 76rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #ecfeff;
  color: #0f8f99;
  font-size: 30rpx;
  font-weight: 900;
  flex-shrink: 0;
}

.preview-avatar {
  display: block;
  overflow: hidden;
}

.home-preview-card {
  gap: 22rpx;
  padding: 24rpx;
}

.home-preview-body {
  padding: 0;
}

.home-preview-body .ux-badge-row {
  margin-top: 12rpx;
}

.vehicle-status-badge.online {
  background: #e8f5ef;
  color: #087a67;
}

.vehicle-status-badge.warning {
  background: #fef4df;
  color: #815815;
}

.vehicle-status-badge.error {
  background: #fceae8;
  color: #b42318;
}

.vehicle-status-badge.offline {
  background: #edf2f7;
  color: #536377;
}

.quick-body {
  flex: 1;
  min-width: 0;
}

.quick-arrow {
  flex-shrink: 0;
  color: #98a2b3;
}

.section-row {
  margin-bottom: 16rpx;
}

.section-row .ux-section-title {
  margin-bottom: 0;
}

.section-link {
  flex-shrink: 0;
  color: #0f8f99;
  font-size: 24rpx;
  font-weight: 800;
}

.empty-card {
  margin-bottom: 22rpx;
  padding: 28rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  color: #697586;
  font-size: 26rpx;
}

.add-henhouse-button {
  width: 100%;
  height: 84rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10rpx;
  background: #ffffff;
  color: #172033;
  font-size: 28rpx;
  font-weight: 900;
}

@media (max-width: 767px) {
  .home-hero-admin {
    margin: 24rpx 24rpx 0;
    border-radius: 16rpx;
  }

  .home-hero-admin .home-hero-content {
    padding: 24rpx;
  }
}

@media (min-width: 768px) {
  .home-hero {
    max-width: 1376px;
    margin: 24px 24px 0;
    border-radius: 16px;
  }

  .home-hero-content {
    padding: 24px;
  }
}

@media (min-width: 1024px) {
  .home-hero {
    height: 220px;
  }

  .home-hero-content {
    flex-direction: row;
    align-items: center;
    gap: 20px;
  }

  .balance-panel {
    width: min(45%, 440px);
  }
}

@media (min-width: 1200px) {
  .home-hero {
    width: calc(100% - 64px);
    margin: 28px auto 0;
  }
}
</style>
