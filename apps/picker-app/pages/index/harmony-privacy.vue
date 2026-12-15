<template>
  <view class="privacy-page">
    <text class="privacy-brand">智捡管家</text>
    <view v-if="needsPrivacyConsent" class="privacy-overlay">
      <view class="privacy-dialog" role="dialog" aria-modal="true" aria-label="用户服务协议与隐私政策">
        <text class="privacy-title">用户服务协议与隐私政策</text>
        <text class="privacy-message">欢迎使用智捡管家。为提供账号登录、车辆管理等服务，我们会处理您提供的账号资料和相关车辆使用信息。请阅读以下协议，了解个人信息的处理方式和您的权利。</text>
        <LegalLinks />
        <view class="privacy-actions">
          <button class="ux-action-button ghost" @click="declinePrivacy">不同意</button>
          <button class="ux-action-button" @click="acceptPrivacy">同意并继续</button>
        </view>
      </view>
    </view>
  </view>
</template>

<script setup>
import { onMounted } from 'vue'
import LegalLinks from '../../components/uxbox/LegalLinks.vue'
import { hasHarmonyPrivacyConsent, saveHarmonyPrivacyConsent } from '../../stores/harmonyPrivacy'
import { refreshViewport } from '../../stores/viewport'

const needsPrivacyConsent = !hasHarmonyPrivacyConsent()

onMounted(() => {
  if (!needsPrivacyConsent) openApp()
})

function acceptPrivacy() {
  saveHarmonyPrivacyConsent()
  refreshViewport()
  openApp()
}

function declinePrivacy() {
  uni.showToast({ title: '同意协议后才能进入应用', icon: 'none' })
}

function openApp() {
  uni.reLaunch({ url: '/pages/index/index' })
}
</script>

<style scoped>
.privacy-page {
  min-height: 100vh;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #f6f8fb;
  color: #172033;
}

.privacy-brand {
  font-size: 46rpx;
  font-weight: 900;
}

.privacy-overlay {
  position: fixed;
  inset: 0;
  z-index: 10;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 24px;
  background: rgba(23, 32, 51, 0.5);
}

.privacy-dialog {
  box-sizing: border-box;
  width: 100%;
  max-width: 400px;
  max-height: 100%;
  overflow-y: auto;
  padding: 24px;
  border-radius: 18px;
  background: #fff;
}

.privacy-title {
  display: block;
  font-size: 20px;
  font-weight: 800;
}

.privacy-message {
  display: block;
  margin: 12px 0;
  color: #39475b;
  font-size: 15px;
  line-height: 1.7;
}

.privacy-actions {
  display: flex;
  gap: 12px;
  margin-top: 20px;
}

.privacy-actions .ux-action-button {
  flex: 1;
  width: auto;
  min-height: 44px;
  margin: 0;
  padding: 0 8px;
  font-size: 15px;
}

.privacy-actions .ux-action-button:not(.ghost) {
  background: #096a74;
}
</style>
