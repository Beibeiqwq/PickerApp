<template>
  <view class="ux-sidebar" :class="{ 'ux-sidebar-collapsed': collapsed, 'ux-sidebar-in-drawer': drawer }">
    <view class="ux-sidebar-brand">
      <view v-if="!collapsed && showCarMark" class="ux-sidebar-avatar ux-sidebar-brand-mark" aria-hidden="true">
        <UxIcon name="car" :size="48" />
      </view>
      <image v-else-if="!collapsed" class="ux-sidebar-avatar" src="/static/logo.png" mode="aspectFill" />
      <view v-if="!collapsed">
        <text class="ux-sidebar-name">智捡管家</text>
        <text class="ux-sidebar-caption">{{ terminalLabel }}</text>
      </view>
      <button class="ux-sidebar-toggle" :aria-label="drawer ? '关闭导航' : collapsed ? '展开导航' : '收起导航'" @click="$emit('toggle')">
        <UxIcon :name="drawer ? 'close' : collapsed ? 'chevron-right' : 'chevron-left'" :size="32" />
      </button>
    </view>

    <scroll-view scroll-y class="ux-sidebar-scroll">
      <view v-for="group in groups" :key="group.title" class="ux-sidebar-group">
        <text v-if="!collapsed" class="ux-sidebar-caption">{{ group.title }}</text>
        <button
          v-for="item in group.items"
          :key="item.id"
          class="ux-sidebar-link"
          :class="{ 'ux-sidebar-link-active': activeItem === item }"
          :aria-current="activeItem === item ? 'page' : undefined"
          @click="go(item.pageId)"
        >
          <UxIcon :name="item.icon" :size="34" />
          <text>{{ item.label }}</text>
        </button>
      </view>
    </scroll-view>

    <view class="ux-sidebar-user">
      <view v-if="showCarMark && !avatar" class="ux-sidebar-avatar ux-sidebar-profile-mark" aria-hidden="true">
        <UxIcon name="car" :size="48" />
      </view>
      <image v-else class="ux-sidebar-avatar" :src="avatar || '/static/logo.png'" mode="aspectFill" />
      <view v-if="!collapsed" class="ux-sidebar-user-copy">
        <text class="ux-sidebar-name">{{ user.displayName || user.phone || '当前用户' }}</text>
        <text class="ux-sidebar-caption">{{ admin ? '管理员' : '普通用户' }}</text>
      </view>
      <button class="ux-sidebar-toggle" aria-label="退出登录" @click="signOut">
        <UxIcon name="logout" :size="34" />
      </button>
    </view>
  </view>
</template>

<script setup>
import { computed, onMounted } from 'vue'
import { IS_H5, IS_WECHAT_MINI_PROGRAM } from '../../config/platform'
import { getUxRoute, getUxSidebarGroups, resolveUxImageUrl } from '../../data/uxbox'
import { logout } from '../../services/authApi'
import { refreshCustomerFeatures, useCustomerFeatures } from '../../stores/features'
import UxIcon from './UxIcon.vue'

const props = defineProps({
  user: { type: Object, required: true },
  collapsed: Boolean,
  drawer: Boolean,
  currentRoute: { type: String, default: '' },
  terminalLabel: { type: String, default: '' }
})
const emit = defineEmits(['toggle', 'select'])

const admin = computed(() => props.user.role === 'admin')
const { features } = useCustomerFeatures()
const groups = computed(() => getUxSidebarGroups(admin.value).map((group) => ({
  ...group,
  items: group.items.filter((item) => item.pageId !== 'top_up_account' || features.value?.simulatedRecharge)
})))

onMounted(() => {
  if (!admin.value) refreshCustomerFeatures()
})
const showCarMark = IS_H5 || IS_WECHAT_MINI_PROGRAM
const avatar = computed(() => resolveUxImageUrl(props.user.avatarUrl))
const parents = {
  'pages/admin/index': 'home_dashboard',
  'pages/admin/vehicle-detail': 'admin_vehicles',
  'pages/henhouses/add': 'henhouse_management',
  'pages/henhouses/detail': 'henhouse_management',
  'pages/henhouses/edit': 'henhouse_management',
  'pages/robots/add': 'picker_robot_list',
  'pages/robots/detail': 'picker_robot_list',
  'pages/robots/rental': 'picker_robot_list',
  'pages/robots/daily-fee': 'picker_robot_list',
  'pages/robots/deposit': 'picker_robot_list',
  'pages/robots/status': 'picker_robot_list',
  'pages/robots/fault': 'picker_robot_message_center',
  'pages/profile/edit': 'user_profile',
  'pages/profile/transactions': 'user_profile',
  'pages/recharge/history': 'top_up_account',
  'pages/recharge/success': 'top_up_account'
}

const activeItem = computed(() => {
  const items = groups.value.flatMap((group) => group.items)
  const route = '/' + props.currentRoute
  const exact = items.find((item) => getUxRoute(item.pageId) === route)
  if (exact) return exact

  let parent = parents[props.currentRoute]
  if (admin.value && (route === getUxRoute('picker_robot_list') || parent === 'picker_robot_list')) {
    parent = 'admin_vehicles'
  }
  return items.find((item) => item.pageId === parent)
})

function go(pageId) {
  const url = getUxRoute(pageId)
  emit('select')
  if ('/' + props.currentRoute !== url) uni.reLaunch({ url })
}

function signOut() {
  uni.showModal({
    title: '退出登录',
    content: '确认退出当前账号？',
    success: async ({ confirm }) => {
      if (!confirm) return
      try {
        await logout()
      } catch {
        // 即使网络不可用，logout 也会清除本地会话。
      }
      uni.reLaunch({ url: getUxRoute('login_page') })
    }
  })
}
</script>

<style scoped>
.ux-sidebar-in-drawer {
  height: 100%;
  max-width: 84vw;
  padding-left: max(12px, var(--ux-safe-left, 0px));
}
</style>
