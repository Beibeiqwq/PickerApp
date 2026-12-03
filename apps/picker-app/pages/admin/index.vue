<template>
  <UxShell title="后台管理" active-tab="profile" show-back>
    <view class="ux-content">
      <view class="admin-summary">
        <view class="summary-icon">
          <UxIcon name="settings" :size="54" />
        </view>
        <view class="summary-main">
          <text class="summary-title">后台管理</text>
          <text class="summary-desc">维护当前客户下的用户、车辆、押金和账户流水</text>
        </view>
      </view>

      <view class="menu-card">
        <view
          v-for="item in menuItems"
          :key="item.pageId"
          class="menu-row"
          @click="goPage(item.pageId)"
        >
          <view class="menu-icon">
            <UxIcon :name="item.icon" :size="44" />
          </view>
          <view class="menu-body">
            <text class="menu-title">{{ item.title }}</text>
            <text class="menu-desc">{{ item.desc }}</text>
          </view>
          <UxIcon class="menu-arrow" name="chevron-right" :size="32" />
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute } from '../../data/uxbox'

const menuItems = [
  { title: '功能开关', desc: '管理用户可用的自助功能', pageId: 'admin_features', icon: 'settings' },
  { title: '用户管理', desc: '新增用户、分配角色和小车权限', pageId: 'admin_users', icon: 'user' },
  { title: '车辆管理', desc: '查看车辆状态，维护车辆和扣费规则', pageId: 'admin_vehicles', icon: 'truck' },
  { title: '流水明细', desc: '查看当前客户下的账户交易流水', pageId: 'admin_transactions', icon: 'list' },
  { title: '押金管理', desc: '集中管理车辆押金和退还审核', pageId: 'admin_deposits', icon: 'wallet' },
  { title: '发布公告', desc: '向当前客户下全部活跃账号发布消息', pageId: 'admin_announcements', icon: 'message' }
]

function goPage(pageId) {
  uni.navigateTo({ url: getUxRoute(pageId) })
}
</script>

<style>
.admin-summary,
.menu-card {
  margin-bottom: 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
}

.admin-summary {
  padding: 28rpx;
  display: flex;
  align-items: center;
  gap: 22rpx;
  background: linear-gradient(135deg, #ecfeff, #f0fdf4);
  border-color: #bae6fd;
}

.summary-icon {
  width: 96rpx;
  height: 96rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  background: #ffffff;
  color: #0f8f99;
}

.summary-main {
  flex: 1;
  min-width: 0;
}

.summary-title {
  display: block;
  color: #172033;
  font-size: 36rpx;
  font-weight: 900;
}

.summary-desc {
  display: block;
  margin-top: 8rpx;
  color: #697586;
  font-size: 24rpx;
  line-height: 1.4;
}

.menu-card {
  overflow: hidden;
}

.menu-row {
  min-height: 156rpx;
  padding: 30rpx 28rpx;
  display: flex;
  align-items: center;
  gap: 24rpx;
  border-top: 1rpx solid #edf1f5;
  box-sizing: border-box;
}

.menu-row:first-child {
  border-top: 0;
}

.menu-icon {
  width: 92rpx;
  height: 92rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  background: #ecfeff;
  color: #0f8f99;
}

.menu-body {
  flex: 1;
  min-width: 0;
}

.menu-title {
  display: block;
  color: #172033;
  font-size: 32rpx;
  font-weight: 900;
}

.menu-desc {
  display: block;
  margin-top: 10rpx;
  color: #697586;
  font-size: 24rpx;
  line-height: 1.45;
}

.menu-arrow {
  flex-shrink: 0;
  color: #98a2b3;
}
</style>
