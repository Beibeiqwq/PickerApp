import { computed, reactive } from 'vue'
import { getRuntimePlatformInfo } from '../config/platform'
// #ifdef APP-HARMONY
import { hasHarmonyPrivacyConsent } from './harmonyPrivacy'
// #endif

export const BREAKPOINTS = {
  TABLET_PORTRAIT: 768,
  TABLET_LANDSCAPE: 1024,
  PC_DESKTOP: 1200
}

const viewportState = reactive({
  windowWidth: 375,
  windowHeight: 667,
  screenWidth: 375,
  screenHeight: 667,
  statusBarHeight: 0,
  safeAreaTop: 0,
  safeAreaBottom: 0,
  safeAreaLeft: 0,
  safeAreaRight: 0,
  orientation: 'portrait',
  mode: 'phone',
  isTabletDevice: false,
  isIOS: false,
  isAndroid: false,
  isMiniProgram: false,
  isApp: false,
  isH5: false,
  terminalLabel: '移动终端',
  sidebarCollapsed: false,
  sidebarUserToggled: false
})

let listenerInitialized = false

export function refreshViewport(resizeSize = null) {
  let sys = {}
  try {
    // #ifdef MP-WEIXIN || APP-HARMONY
    sys = uni.getWindowInfo() || {}
    // #endif
    // #ifndef MP-WEIXIN || APP-HARMONY
    sys = uni.getSystemInfoSync() || {}
    // #endif
  } catch {
    sys = {}
  }

  // #ifdef APP-HARMONY
  const runtimeInfo = hasHarmonyPrivacyConsent() ? getRuntimePlatformInfo() : null
  // #endif
  // #ifndef APP-HARMONY
  const runtimeInfo = getRuntimePlatformInfo()
  // #endif
  const windowWidth = Number(
    resizeSize?.windowWidth || sys.windowWidth || sys.screenWidth || 375
  )
  const windowHeight = Number(
    resizeSize?.windowHeight || sys.windowHeight || sys.screenHeight || 667
  )
  const screenWidth = Number(sys.screenWidth || windowWidth)
  const screenHeight = Number(sys.screenHeight || windowHeight)
  const statusBarHeight = Number(sys.statusBarHeight || 0)
  const safeInsets = sys.safeAreaInsets || {}
  const safeAreaTop = Number(safeInsets.top ?? statusBarHeight ?? 0)
  const safeAreaBottom = Number(
    safeInsets.bottom ??
    (sys.safeArea && screenHeight > sys.safeArea.bottom
      ? screenHeight - sys.safeArea.bottom
      : 0)
  )

  let mode = 'phone'
  if (windowWidth >= BREAKPOINTS.PC_DESKTOP) {
    mode = 'pc'
  } else if (windowWidth >= BREAKPOINTS.TABLET_LANDSCAPE) {
    mode = 'tablet-landscape'
  } else if (windowWidth >= BREAKPOINTS.TABLET_PORTRAIT) {
    mode = 'tablet-portrait'
  }

  viewportState.windowWidth = windowWidth
  viewportState.windowHeight = windowHeight
  viewportState.screenWidth = screenWidth
  viewportState.screenHeight = screenHeight
  viewportState.statusBarHeight = statusBarHeight
  viewportState.safeAreaTop = safeAreaTop
  viewportState.safeAreaBottom = safeAreaBottom
  viewportState.safeAreaLeft = Number(safeInsets.left || 0)
  viewportState.safeAreaRight = Number(safeInsets.right || 0)
  viewportState.orientation = windowWidth > windowHeight ? 'landscape' : 'portrait'
  viewportState.mode = mode
  // #ifdef APP-HARMONY
  if (!runtimeInfo) return viewportState
  // #endif
  viewportState.isTabletDevice = runtimeInfo.isTablet || (windowWidth >= BREAKPOINTS.TABLET_PORTRAIT && windowWidth < BREAKPOINTS.PC_DESKTOP)
  viewportState.isIOS = runtimeInfo.isIOS
  viewportState.isAndroid = runtimeInfo.isAndroid
  viewportState.isMiniProgram = runtimeInfo.isMiniProgram
  viewportState.isApp = runtimeInfo.isApp
  viewportState.isH5 = runtimeInfo.isH5
  viewportState.terminalLabel = runtimeInfo.terminalLabel

  if (!viewportState.sidebarUserToggled) {
    viewportState.sidebarCollapsed = mode === 'tablet-portrait'
  }

  return viewportState
}

export function initViewportListener() {
  refreshViewport()
  if (listenerInitialized) return
  listenerInitialized = true

  if (typeof uni.onWindowResize === 'function') {
    uni.onWindowResize((res) => {
      refreshViewport(res?.size || null)
    })
  }
}

export function toggleSidebarCollapsed(forceValue) {
  viewportState.sidebarUserToggled = true
  viewportState.sidebarCollapsed = typeof forceValue === 'boolean'
    ? forceValue
    : !viewportState.sidebarCollapsed
}

export function useViewport() {
  if (!listenerInitialized) {
    refreshViewport()
  }

  const isCompact = computed(() => viewportState.windowWidth < BREAKPOINTS.TABLET_PORTRAIT)
  const isWide = computed(() => viewportState.windowWidth >= BREAKPOINTS.TABLET_PORTRAIT)
  const isSplitView = computed(() => viewportState.windowWidth >= BREAKPOINTS.TABLET_LANDSCAPE)
  const isDesktop = computed(() => viewportState.windowWidth >= BREAKPOINTS.PC_DESKTOP)

  return {
    viewport: viewportState,
    isCompact,
    isWide,
    isSplitView,
    isDesktop,
    refreshViewport,
    toggleSidebarCollapsed
  }
}
