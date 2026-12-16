<template>
  <view v-if="notice" class="ux-push-banner" aria-live="polite">
    <button class="ux-push-target" @click="openNotice">
      <view class="ux-push-bell" aria-hidden="true">
        <UxIcon name="bell" :size="34" />
      </view>
      <view class="ux-push-copy">
        <text class="ux-push-title">{{ notice.title }}</text>
        <text v-if="content" class="ux-push-text">{{ content }}</text>
      </view>
    </button>
    <button class="ux-push-close" aria-label="关闭通知" @click="dismissPushNotice">
      <UxIcon name="close" :size="28" />
    </button>
  </view>
</template>

<script setup>
import { computed } from 'vue'
import { dismissPushNotice, pushNotice as notice } from '../../stores/pushNotice'
import { navigateByPushPayload } from '../../utils/navigation'
import { formatFaultPreview, formatStatusMessage } from '../../utils/status'
import UxIcon from './UxIcon.vue'

const content = computed(() => {
  const { content, payload } = notice.value || {}
  if ((payload?.type || payload?.messageType) !== 'vehicle_alert') return content

  const preview = formatStatusMessage(formatFaultPreview(content))
  return /[\u3400-\u9fff]/.test(preview) ? preview : '请查看故障详情'
})

function openNotice() {
  if (!notice.value) return
  const { payload } = notice.value
  dismissPushNotice()
  navigateByPushPayload(payload)
}
</script>

<style scoped>
.ux-push-banner {
  position: absolute;
  z-index: 40;
  top: var(--ux-push-top, 0px);
  top: max(var(--ux-push-top, 0px), env(safe-area-inset-top, 0px));
  left: 12px;
  right: 12px;
  max-width: 440px;
  margin: 8px auto 0;
  padding: 4px 6px 4px 4px;
  box-sizing: border-box;
  display: flex;
  align-items: center;
  gap: 4px;
  border: 1px solid #dfe9eb;
  border-radius: 16px;
  background: #fff;
  box-shadow: 0 6px 20px rgba(23, 32, 51, 0.14);
  animation: ux-push-enter 180ms ease-out;
}

.ux-push-target,
.ux-push-close {
  display: flex;
  align-items: center;
  margin: 0;
  border: 0;
  border-radius: 12px;
  background: transparent;
}

.ux-push-target {
  flex: 1;
  min-width: 0;
  gap: 10px;
  padding: 7px;
  text-align: left;
}

.ux-push-bell {
  display: flex;
  flex: 0 0 36px;
  height: 36px;
  align-items: center;
  justify-content: center;
  border-radius: 11px;
  color: #096a74;
  background: #e8f5f6;
}

.ux-push-copy {
  flex: 1;
  min-width: 0;
}

.ux-push-title,
.ux-push-text {
  display: block;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
  line-height: 1.35;
}

.ux-push-title {
  color: #172033;
  font-size: 14px;
  font-weight: 700;
}

.ux-push-text {
  margin-top: 2px;
  color: #44536a;
  font-size: 12px;
}

.ux-push-close {
  flex: 0 0 44px;
  height: 44px;
  justify-content: center;
  color: #526178;
}

@keyframes ux-push-enter {
  from {
    opacity: 0;
    transform: translateY(-8px);
  }
  to {
    opacity: 1;
    transform: translateY(0);
  }
}

@media (prefers-reduced-motion: reduce) {
  .ux-push-banner {
    animation: none;
  }
}
</style>
