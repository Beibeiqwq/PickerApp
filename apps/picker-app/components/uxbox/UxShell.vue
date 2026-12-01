<template>
  <view class="ux-page ux-workspace" :class="{ 'ux-page-tabbed': showTabs }" :style="workspaceStyle">
    <UxSidebar
      v-if="showSidebar"
      :user="user"
      :collapsed="viewport.sidebarCollapsed"
      :current-route="currentRoute"
      :terminal-label="viewport.terminalLabel"
      @toggle="toggleSidebarCollapsed()"
    />
    <view class="ux-main">
      <view v-if="showHeader" class="ux-header" :style="headerStyle">
        <button v-if="showBack" class="ux-icon-button" aria-label="返回" @click="goBack">
          <UxIcon name="chevron-left" :size="38" />
        </button>
        <view v-else class="ux-header-space"></view>
        <text class="ux-header-title" :style="titleStyle">{{ title }}</text>
        <button v-if="rightIcon" class="ux-icon-button" :aria-label="rightText || '页面操作'" @click="$emit('rightClick')">
          <UxIcon :name="rightIcon" :size="38" />
        </button>
        <button v-else-if="rightText" class="ux-header-action" @click="$emit('rightClick')">{{ rightText }}</button>
        <view v-else class="ux-header-space"></view>
      </view>

      <scroll-view scroll-y class="ux-scroll">
        <view v-if="$slots['split-right']" class="ux-content ux-split-layout">
          <view class="ux-split-panel"><slot /></view>
          <view class="ux-split-panel"><slot name="split-right" /></view>
        </view>
        <slot v-else />
      </scroll-view>

      <view v-if="showTabs" class="ux-tabbar">
        <button
          v-for="item in tabs"
          :key="item.id"
          class="ux-tab"
          :class="{ active: activeTab === item.id }"
          @click="goTab(item)"
        >
          <view class="ux-tab-mark">
            <UxIcon :name="item.icon" :size="30" />
            <text v-if="item.badge" class="ux-tab-badge">{{ item.badge }}</text>
          </view>
          <text class="ux-tab-label">{{ item.label }}</text>
        </button>
      </view>
      <UxPushBanner v-if="user" />
    </view>
  </view>
</template>

<script setup>
import { computed } from 'vue'
import { UX_ADMIN_TABS, UX_TABS, getUxRoute } from '../../data/uxbox'
import { getCurrentUser } from '../../stores/session'
import { useViewport } from '../../stores/viewport'
import { smartBack } from '../../utils/navigation'
import UxIcon from './UxIcon.vue'
import UxPushBanner from './UxPushBanner.vue'
import UxSidebar from './UxSidebar.vue'

const props = defineProps({
  title: { type: String, default: '' },
  showBack: { type: Boolean, default: false },
  showHeader: { type: Boolean, default: true },
  rightText: { type: String, default: '' },
  rightIcon: { type: String, default: '' },
  activeTab: { type: String, default: '' }
})
defineEmits(['rightClick'])

const { viewport, isWide, toggleSidebarCollapsed } = useViewport()
const user = getCurrentUser()
const pages = getCurrentPages()
const currentRoute = pages[pages.length - 1]?.route || ''
const showSidebar = computed(() => isWide.value && Boolean(user))
const showTabs = computed(() => !isWide.value && Boolean(props.activeTab))
const tabs = user?.role === 'admin' ? UX_ADMIN_TABS : UX_TABS

const menuRect = computed(() => {
  // #ifdef MP-WEIXIN
  if (viewport.windowWidth && typeof uni.getMenuButtonBoundingClientRect === 'function') {
    return uni.getMenuButtonBoundingClientRect()
  }
  // #endif
  return null
})
const statusHeight = computed(() => Math.max(viewport.statusBarHeight, viewport.safeAreaTop))
const navHeight = computed(() => menuRect.value?.height
  ? Math.max(0, menuRect.value.top - statusHeight.value) * 2 + menuRect.value.height
  : Math.min(viewport.windowWidth, 375) * 56 / 375
)
const headerHeight = computed(() => props.showHeader ? statusHeight.value + navHeight.value : 0)
const workspaceStyle = computed(() => ({
  '--ux-safe-top': statusHeight.value + 'px',
  '--ux-safe-bottom': viewport.safeAreaBottom + 'px',
  '--ux-safe-left': viewport.safeAreaLeft + 'px',
  '--ux-safe-right': viewport.safeAreaRight + 'px',
  '--ux-header-height': headerHeight.value + 'px'
}))
const headerStyle = computed(() => ({
  height: headerHeight.value + 'px',
  paddingTop: statusHeight.value + 'px',
  paddingRight: menuRect.value?.left
    ? Math.max(16, viewport.windowWidth - menuRect.value.left + 8) + 'px'
    : undefined
}))
const titleStyle = computed(() => ({
  top: statusHeight.value + 'px',
  height: navHeight.value + 'px'
}))

function goBack() {
  smartBack(user ? 'home_dashboard' : 'login_page')
}

function goTab(item) {
  const url = getUxRoute(item.pageId)
  if ('/' + currentRoute !== url) uni.reLaunch({ url })
}
</script>
