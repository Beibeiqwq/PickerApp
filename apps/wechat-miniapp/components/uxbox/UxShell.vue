<template>
  <view class="ux-page" :class="{ 'ux-page-tabbed': activeTab }">
    <view v-if="showHeader" class="ux-header" :style="headerStyle">
      <button v-if="showBack" class="ux-icon-button" @click="goBack">
        <UxIcon name="chevron-left" :size="38" />
      </button>
      <view v-else class="ux-header-space"></view>
      <text class="ux-header-title" :style="titleStyle">{{ title }}</text>
      <button v-if="rightIcon" class="ux-icon-button" @click="$emit('rightClick')">
        <UxIcon :name="rightIcon" :size="38" />
      </button>
      <button v-else-if="rightText" class="ux-header-action" @click="$emit('rightClick')">{{ rightText }}</button>
      <view v-else class="ux-header-space"></view>
    </view>

    <scroll-view scroll-y class="ux-scroll" :class="{ 'ux-scroll-full': !showHeader }" :style="scrollStyle">
      <slot></slot>
    </scroll-view>

    <view v-if="activeTab" class="ux-tabbar">
      <view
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
      </view>
    </view>
  </view>
</template>

<script setup>
import { computed, onMounted, ref } from 'vue'
import { UX_ADMIN_TABS, UX_TABS, getUxRoute } from '../../data/uxbox'
import { getCurrentUser } from '../../stores/session'
import UxIcon from './UxIcon.vue'

const props = defineProps({
  title: {
    type: String,
    default: ''
  },
  showBack: {
    type: Boolean,
    default: false
  },
  showHeader: {
    type: Boolean,
    default: true
  },
  rightText: {
    type: String,
    default: ''
  },
  rightIcon: {
    type: String,
    default: ''
  },
  activeTab: {
    type: String,
    default: ''
  }
})

defineEmits(['rightClick'])

const navBarHeightPx = ref(typeof uni.upx2px === 'function' ? uni.upx2px(112) : 56)
const statusBarHeightPx = ref(0)
const headerRightPaddingPx = ref(0)
const tabs = computed(() => getCurrentUser()?.role === 'admin' ? UX_ADMIN_TABS : UX_TABS)
const headerHeightPx = computed(() => statusBarHeightPx.value + navBarHeightPx.value)
const headerStyle = computed(() => {
  const style = {
    height: `${headerHeightPx.value}px`,
    paddingTop: `${statusBarHeightPx.value}px`
  }

  if (headerRightPaddingPx.value > 0) {
    style.paddingRight = `${headerRightPaddingPx.value}px`
  }

  return style
})
const titleStyle = computed(() => ({
  top: `${statusBarHeightPx.value}px`,
  height: `${navBarHeightPx.value}px`
}))
const scrollStyle = computed(() => {
  if (!props.showHeader) {
    return {}
  }

  return {
    height: `calc(100vh - ${headerHeightPx.value}px)`
  }
})

onMounted(() => {
  const systemInfo = uni.getSystemInfoSync()
  statusBarHeightPx.value = Number(systemInfo.statusBarHeight || 0)

  // #ifdef MP-WEIXIN
  if (typeof uni.getMenuButtonBoundingClientRect === 'function') {
    const menu = uni.getMenuButtonBoundingClientRect()
    if (menu?.top && menu?.height) {
      navBarHeightPx.value = (Number(menu.top) - statusBarHeightPx.value) * 2 + Number(menu.height)
    }
    if (menu?.left && systemInfo.windowWidth) {
      headerRightPaddingPx.value = Number(systemInfo.windowWidth) - Number(menu.left) + 8
    }
  }
  // #endif
})

function goBack() {
  uni.navigateBack({
    fail: () => {
      uni.reLaunch({ url: getUxRoute('home_dashboard') })
    }
  })
}

function goTab(item) {
  uni.reLaunch({ url: getUxRoute(item.pageId) })
}
</script>
