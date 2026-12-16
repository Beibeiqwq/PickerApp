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
      <view v-if="showHeader" class="ux-header" :class="{ 'ux-header-admin-mobile': useDrawer }" :style="headerStyle">
        <view v-if="useDrawer" class="ux-header-leading">
          <button v-if="showBack" class="ux-icon-button" aria-label="返回" @click="goBack">
            <UxIcon name="chevron-left" :size="38" />
          </button>
          <button class="ux-icon-button" aria-label="打开导航" :aria-expanded="drawerOpen" @click="drawerOpen = true">
            <UxIcon name="menu" :size="38" />
          </button>
        </view>
        <button v-else-if="showBack" class="ux-icon-button" aria-label="返回" @click="goBack">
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
    <view v-if="useDrawer && drawerOpen" class="ux-nav-overlay" @keydown.esc="closeDrawer">
      <view class="ux-nav-backdrop" @click="closeDrawer"></view>
      <view class="ux-nav-drawer" role="dialog" aria-modal="true" aria-label="管理导航">
        <UxSidebar
          :user="user"
          :current-route="currentRoute"
          :terminal-label="viewport.terminalLabel"
          drawer
          @toggle="closeDrawer"
          @select="closeDrawer"
        />
      </view>
    </view>
    <slot name="overlay" />
  </view>
</template>

<script setup>
import { computed, ref, watch } from 'vue'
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
const useDrawer = computed(() => !isWide.value && user?.role === 'admin')
const drawerOpen = ref(false)

watch(isWide, closeDrawer)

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
  '--ux-push-top': (menuRect.value?.height ? statusHeight.value + navHeight.value : statusHeight.value) + 'px',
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

function closeDrawer() {
  drawerOpen.value = false
}

function goTab(item) {
  const url = getUxRoute(item.pageId)
  if ('/' + currentRoute !== url) uni.reLaunch({ url })
}
</script>

<style scoped>
.ux-header-admin-mobile {
  padding-left: 12rpx;
}

.ux-header-leading {
  display: flex;
  flex-shrink: 0;
}

.ux-header-admin-mobile .ux-header-title {
  position: static;
  flex: 1;
  width: auto;
  overflow: hidden;
  transform: none;
}

.ux-nav-overlay,
.ux-nav-backdrop {
  position: fixed;
  inset: 0;
}

.ux-nav-overlay {
  z-index: 60;
}

.ux-nav-backdrop {
  background: rgba(15, 23, 42, 0.42);
}

.ux-nav-drawer {
  position: relative;
  display: flex;
  width: 240px;
  max-width: 84vw;
  height: 100%;
}
</style>
