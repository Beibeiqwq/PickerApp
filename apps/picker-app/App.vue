<script>
import { initViewportListener, refreshViewport } from './stores/viewport'
// #ifdef H5
import { startWebNotifications, stopWebNotifications } from './services/webNotifications'
// #endif

// #ifdef APP-PLUS
import { applyScreenOrientationPolicy } from './utils/device'
import { restoreAppPushListener } from './services/pushApi'
// #endif

export default {
  onLaunch() {
    initViewportListener()
    // #ifdef APP-PLUS
    applyScreenOrientationPolicy()
    restoreAppPushListener()
    // #endif
  },
  onShow() {
    refreshViewport()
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
