<template>
  <view v-if="notice" class="ux-push-banner" aria-live="polite">
    <UxIcon name="bell" :size="34" />
    <view class="ux-push-copy">
      <text class="ux-push-title">{{ notice.title }}</text>
      <text v-if="notice.content" class="ux-push-text">{{ notice.content }}</text>
    </view>
    <button class="ux-push-button" @click="openNotice">查看</button>
    <button class="ux-push-button" aria-label="关闭通知" @click="dismissPushNotice">关闭</button>
  </view>
</template>

<script setup>
import { computed } from 'vue'
import { dismissPushNotice, pushNotice } from '../../stores/pushNotice'
import { getToken } from '../../stores/session'
import { navigateByPushPayload } from '../../utils/navigation'
import UxIcon from './UxIcon.vue'

const notice = computed(() => pushNotice.value?.token === getToken() ? pushNotice.value : null)

function openNotice() {
  const payload = notice.value?.payload
  dismissPushNotice()
  navigateByPushPayload(payload)
}
</script>

<style>
.ux-push-banner {
  position: absolute;
  z-index: 40;
  top: max(var(--ux-safe-top, 0px), env(safe-area-inset-top, 0px));
  left: 12px;
  right: 12px;
  max-width: 480px;
  margin: 8px auto 0;
  padding: 12px;
  display: flex;
  align-items: center;
  gap: 8px;
  border: 1px solid #b9dde0;
  border-radius: 12px;
  background: #fff;
  color: #096a74;
  box-shadow: 0 6px 20px rgba(23, 32, 51, 0.12);
}

.ux-push-copy {
  display: grid;
  gap: 4px;
  flex: 1;
  min-width: 0;
}

.ux-push-title,
.ux-push-text {
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.ux-push-title {
  font-size: 14px;
  font-weight: 700;
}

.ux-push-text {
  color: #44536a;
  font-size: 12px;
}

.ux-push-button {
  flex: 0 0 auto;
  padding: 8px;
  margin: 0;
  font-size: 12px;
  color: #096a74;
  background: #e8f5f6;
}
</style>
