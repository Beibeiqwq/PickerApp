<script>
import { initViewportListener, refreshViewport } from './stores/viewport'
// #ifdef H5
import { startWebNotifications, stopWebNotifications } from './services/webNotifications'
// #endif

// #ifdef APP-PLUS
import { applyScreenOrientationPolicy } from './utils/device'
import { bindPushAccount, initAppPushListener } from './services/pushApi'
import { getToken } from './stores/session'
// #endif

export default {
  onLaunch() {
    initViewportListener()
    // #ifdef APP-PLUS
    applyScreenOrientationPolicy()
    initAppPushListener()
    // #endif
  },
  onShow() {
    refreshViewport()
    // #ifdef APP-PLUS
    if (getToken()) void bindPushAccount().catch(() => {})
    // #endif
    // #ifdef H5
    startWebNotifications()
    // #endif
  },
  onHide() {
    // #ifdef H5
    stopWebNotifications()
    // #endif
  }
}
</script>

<style>
@import './styles/uxbox.css';
</style>
