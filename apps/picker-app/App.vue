<script>
import { initViewportListener, refreshViewport } from './stores/viewport'
import { startMessageNotifications, stopMessageNotifications } from './services/messageNotifications'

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
    startMessageNotifications()
  },
  onHide() {
    stopMessageNotifications()
  }
}
</script>

<style>
@import './styles/uxbox.css';
</style>
