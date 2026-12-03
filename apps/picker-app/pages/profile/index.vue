<template>
  <UxShell title="个人信息" active-tab="profile" show-back>
    <view class="ux-content">
      <view class="ux-split-layout">
        <view class="ux-split-panel">
          <view class="profile-overview">
            <image v-if="profile.avatarUrl" class="profile-avatar" :src="profile.avatarUrl" mode="aspectFill" />
            <view v-else class="profile-avatar avatar-fallback">
              <UxIcon name="user" :size="58" />
            </view>
            <view class="profile-main">
              <text class="profile-name">{{ displayName }}</text>
              <text class="profile-line">身份：{{ adminMode ? '管理员' : '普通用户' }}</text>
              <text class="profile-line">账号：{{ profile.phone || profile.username || '-' }}</text>
              <text class="profile-line">邮箱：{{ profile.email || '未绑定' }}</text>
            </view>
          </view>

          <!-- #ifdef MP-WEIXIN -->
          <view class="ux-card">
            <LegalLinks />
          </view>
          <!-- #endif -->

          <view v-if="!adminMode" class="balance-preview">
            <text class="balance-label">账户余额</text>
            <view class="balance-row">
              <text class="balance-value">{{ moneyText(profile.balanceCents) }}</text>
              <text class="balance-unit">CNY</text>
            </view>
            <view class="balance-actions">
              <button v-if="features?.simulatedRecharge" class="balance-button primary" @click="goRecharge">
                <UxIcon name="plus" :size="28" />
                <text>充值</text>
              </button>
              <button class="balance-button" @click="goAccount">
                <UxIcon name="wallet" :size="28" />
                <text>详情</text>
              </button>
            </view>
          </view>
        </view>
        <view class="ux-split-panel">
          <view class="menu-card">
            <view
              v-for="item in menuItems"
              :key="item.pageId"
              class="menu-row"
              @click="goPage(item.pageId)"
            >
              <view class="menu-icon">
                <UxIcon :name="item.icon" :size="34" />
              </view>
              <view class="menu-body">
                <text class="menu-title">{{ item.title }}</text>
                <text class="menu-desc">{{ item.desc }}</text>
              </view>
              <UxIcon class="menu-arrow" name="chevron-right" :size="32" />
            </view>
          </view>

          <button class="logout-button ux-content-action" :loading="loggingOut" @click="handleLogout">
            <UxIcon name="logout" :size="30" />
            <text>退出登录</text>
          </button>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { useCustomerFeatures } from '../../stores/features'
import { computed, onMounted, reactive, ref } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
// #ifdef MP-WEIXIN
import LegalLinks from '../../components/uxbox/LegalLinks.vue'
// #endif
import { UX_ADMIN_FUNCTIONS, getUxRoute } from '../../data/uxbox'
import { getCurrentUser } from '../../stores/session'
import { logout } from '../../services/authApi'
import { fetchProfile } from '../../services/profileApi'

const { features } = useCustomerFeatures()
const profile = reactive({
  id: '',
  username: '',
  role: '',
  displayName: '',
  phone: '',
  email: '',
  avatarUrl: '',
  balanceCents: 0
})
const loggingOut = ref(false)
const displayName = computed(() => profile.displayName || profile.username || '用户')
const adminMode = computed(() => profile.role === 'admin')
let loaded = false

const menuItems = computed(() => {
  if (adminMode.value) {
    return [
      { title: '编辑资料', desc: '修改昵称、手机号和邮箱', pageId: 'edit_profile', icon: 'edit' },
      ...UX_ADMIN_FUNCTIONS
    ]
  }

  const items = [
    { title: '编辑资料', desc: '修改昵称、手机号和邮箱', pageId: 'edit_profile', icon: 'edit' },
    { title: '我的鸡房', desc: '管理您的养殖设施', pageId: 'henhouse_management', icon: 'house' },
    { title: '我的小车', desc: '查看捡蛋小车状态', pageId: 'picker_robot_list', icon: 'bot' },
    { title: '账户余额', desc: '查看充值历史和余额', pageId: 'account_balance', icon: 'wallet' },
    { title: '收货地址', desc: '管理您的收货地址', pageId: 'address_management', icon: 'location' },
    { title: '应用设置', desc: '通知、隐私和其他设置', pageId: 'settings_page', icon: 'settings' }
  ]
  return items
})

onMounted(loadProfile)
onShow(() => {
  if (loaded) loadProfile()
})

async function loadProfile() {
  const cachedProfile = getCurrentUser()
  if (cachedProfile) applyProfile(cachedProfile)

  try {
    const profileData = await fetchProfile()
    applyProfile(profileData)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loaded = true
  }
}

function applyProfile(profileData) {
  Object.assign(profile, profileData || {})
}

async function handleLogout() {
  if (loggingOut.value) return
  loggingOut.value = true
  try {
    await logout()
    uni.reLaunch({ url: getUxRoute('login_page') })
  } finally {
    loggingOut.value = false
  }
}

function goPage(pageId) {
  uni.navigateTo({ url: getUxRoute(pageId) })
}

function goAccount() {
  goPage('account_balance')
}

function goRecharge() {
  uni.navigateTo({ url: `${getUxRoute('top_up_account')}?balanceCents=${profile.balanceCents || 0}` })
}

function moneyText(value) {
  return (Number(value || 0) / 100).toFixed(2)
}
</script>

<style scoped>
.profile-overview,
.balance-preview,
.menu-card {
  margin-bottom: 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
}

.profile-overview {
  padding: 28rpx;
  display: flex;
  align-items: center;
  gap: 22rpx;
}

.profile-avatar {
  width: 120rpx;
  height: 120rpx;
  border-radius: 60rpx;
  flex-shrink: 0;
  background: #ccfbf1;
}

.avatar-fallback {
  display: flex;
  align-items: center;
  justify-content: center;
  color: #0f8f99;
}

.profile-main {
  overflow-wrap: anywhere;
  flex: 1;
  min-width: 0;
}

.profile-name {
  display: block;
  margin-bottom: 12rpx;
  color: #172033;
  font-size: 34rpx;
  font-weight: 900;
  line-height: 1.25;
}

.profile-line {
  display: block;
  margin-top: 6rpx;
  color: #697586;
  font-size: 24rpx;
  line-height: 1.35;
}

.balance-preview {
  padding: 32rpx;
  background: linear-gradient(135deg, #ecfeff, #f0fdf4);
  border-color: #bae6fd;
}

.balance-label {
  display: block;
  color: #697586;
  font-size: 24rpx;
  font-weight: 700;
}

.balance-row {
  margin-top: 12rpx;
  display: flex;
  align-items: baseline;
  gap: 12rpx;
}

.balance-value {
  color: #0f8f99;
  font-size: 58rpx;
  font-weight: 900;
  line-height: 1.1;
}

.balance-unit {
  color: #697586;
  font-size: 24rpx;
  font-weight: 700;
}

.balance-actions {
  display: flex;
  gap: 18rpx;
  margin-top: 28rpx;
}

.balance-button {
  flex: 1;
  height: 78rpx;
  margin: 0;
  border: 1rpx solid #cbd5e1;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 8rpx;
  background: #ffffff;
  color: #172033;
  font-size: 27rpx;
  font-weight: 800;
}

.balance-button.primary {
  border: 0;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
}

.menu-card {
  overflow: hidden;
}

.menu-row {
  min-height: 110rpx;
  padding: 20rpx 24rpx;
  display: flex;
  align-items: center;
  gap: 18rpx;
  border-top: 1rpx solid #edf1f5;
  box-sizing: border-box;
}

.menu-row:first-child {
  border-top: 0;
}

.menu-icon {
  width: 64rpx;
  height: 64rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  background: #ecfeff;
  color: #0f8f99;
  font-size: 26rpx;
  font-weight: 900;
}

.menu-body {
  flex: 1;
  min-width: 0;
}

.menu-title {
  display: block;
  color: #172033;
  font-size: 27rpx;
  font-weight: 800;
}

.menu-desc {
  display: block;
  margin-top: 6rpx;
  color: #697586;
  font-size: 22rpx;
  line-height: 1.35;
}

.menu-arrow {
  flex-shrink: 0;
  color: #98a2b3;
}

.logout-button {
  width: 100%;
  height: 86rpx;
  margin: 0;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10rpx;
  background: #dc2626;
  color: #ffffff;
  font-size: 28rpx;
  font-weight: 800;
}
</style>
