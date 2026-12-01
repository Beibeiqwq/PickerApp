<template>
  <view class="login-page" :style="loginInsets">
    <view class="login-hero">
      <image class="login-hero-image" :src="UX_IMAGES.loginHero" mode="aspectFill" />
      <view class="login-hero-mask"></view>
      <view class="login-hero-text">
        <text class="login-title">智捡管家</text>
        <text class="login-subtitle">智能捡蛋机用户管理平台</text>
      </view>
    </view>

    <view class="login-body">
      <view class="ux-field">
        <text class="ux-label">手机号/邮箱</text>
        <input v-model="phone" class="ux-input" placeholder="请输入手机号或邮箱" />
      </view>
      <view class="ux-field">
        <text class="ux-label">密码</text>
        <input v-model="password" class="ux-input" password placeholder="请输入密码" />
      </view>

      <view class="remember-row" @click="remember = !remember">
        <view class="check-box" :class="{ active: remember }">
          <UxIcon v-if="remember" name="check" :size="22" />
        </view>
        <text>记住我</text>
      </view>

      <button class="ux-action-button" :loading="loadingAction === 'login'" @click="handleLogin">
        登录
      </button>

      <view class="divider">
        <view></view>
        <text>或</text>
        <view></view>
      </view>

      <view class="quick-grid">
        <!-- #ifdef MP-WEIXIN -->
        <button
          class="quick-button"
          open-type="getPhoneNumber"
          :loading="loadingAction === 'wechatPhone'"
          :disabled="Boolean(loadingAction)"
          @getphonenumber="handleWechatPhoneLogin"
        >
          <UxIcon name="user" :size="28" />
          <text>手机号快速验证</text>
        </button>
        <!-- #endif -->
        <button class="quick-button" @click="showPending('验证码登录')">验证码登录</button>
      </view>
    </view>

    <view class="login-footer">
      <text class="footer-link" @click="goRegister">注册账户</text>
      <view class="footer-line"></view>
      <text class="footer-link" @click="goForgot">忘记密码</text>
      <text class="footer-tip">登录即表示您同意我们的服务条款</text>
    </view>
  </view>
</template>

<script setup>
import { computed, ref } from 'vue'
import { useViewport } from '../../stores/viewport'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { login } from '../../services/authApi'
// #ifdef MP-WEIXIN
import { loginWithWechatPhone } from '../../services/authApi'
// #endif
import { takePushTarget } from '../../utils/navigation'
import { UX_IMAGES } from '../../data/uxbox'

const { viewport } = useViewport()
const loginInsets = computed(() => ({
  '--login-safe-top': viewport.safeAreaTop + 'px',
  '--login-safe-bottom': viewport.safeAreaBottom + 'px'
}))

const phone = ref('')
const password = ref('')
const remember = ref(false)
const loadingAction = ref('')

async function handleLogin() {
  if (!validateForm()) return

  loadingAction.value = 'login'
  try {
    await login(phone.value, password.value)
    uni.reLaunch({ url: takePushTarget() || '/pages/home/index' })
  } catch (error) {
    uni.showToast({ title: error.message || '登录失败', icon: 'none' })
  } finally {
    loadingAction.value = ''
  }
}

// #ifdef MP-WEIXIN
async function handleWechatPhoneLogin(event) {
  const code = String(event.detail?.code || '').trim()
  if (!code) {
    const quotaExceeded = Number(event.detail?.errno) === 1400001
    uni.showToast({
      title: quotaExceeded ? '手机号验证额度不足' : '未获得手机号授权',
      icon: 'none'
    })
    return
  }

  loadingAction.value = 'wechatPhone'
  try {
    await loginWithWechatPhone(code)
    uni.reLaunch({ url: takePushTarget() || '/pages/home/index' })
  } catch (error) {
    uni.showToast({ title: error.message || '手机号验证登录失败', icon: 'none' })
  } finally {
    loadingAction.value = ''
  }
}

// #endif

function validateForm() {
  if (!phone.value || !password.value) {
    uni.showToast({ title: '请输入手机号和密码', icon: 'none' })
    return false
  }
  return true
}

function goRegister() {
  uni.navigateTo({ url: '/pages/register/index' })
}

function goForgot() {
  uni.navigateTo({ url: '/pages/forgot-password/index' })
}

function showPending(name) {
  uni.showToast({ title: `${name}待接入`, icon: 'none' })
}

</script>

<style>
.login-page {
  min-height: 100vh;
  display: flex;
  flex-direction: column;
  background: #ffffff;
}

.login-hero {
  position: relative;
  height: 384rpx;
  overflow: hidden;
}

.login-hero-image,
.login-hero-mask {
  position: absolute;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  width: 100%;
  height: 100%;
}

.login-hero-mask {
  background: rgba(0, 0, 0, 0.34);
}

.login-hero-text {
  position: relative;
  z-index: 2;
  height: 100%;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  color: #ffffff;
}

.login-title {
  font-size: 56rpx;
  font-weight: 900;
}

.login-subtitle {
  margin-top: 16rpx;
  font-size: 26rpx;
  opacity: 0.92;
}

.login-body {
  flex: 1;
  padding: 48rpx 32rpx;
  box-sizing: border-box;
}

.remember-row {
  display: flex;
  align-items: center;
  gap: 12rpx;
  margin: 6rpx 0 28rpx;
  color: #344054;
  font-size: 26rpx;
}

.check-box {
  width: 30rpx;
  height: 30rpx;
  border: 2rpx solid #0f8f99;
  border-radius: 12rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  color: transparent;
}

.check-box.active {
  background: #0f8f99;
  color: #ffffff;
}

.divider {
  display: flex;
  align-items: center;
  gap: 20rpx;
  margin: 38rpx 0;
  color: #98a2b3;
  font-size: 24rpx;
}

.divider view {
  flex: 1;
  height: 1rpx;
  background: #e4e7ec;
}

.quick-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 20rpx;
}

.quick-button {
  height: 80rpx;
  margin: 0;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  background: #ffffff;
  color: #172033;
  font-size: 26rpx;
  font-weight: 700;
}

.login-footer {
  padding: 28rpx 32rpx 40rpx;
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: center;
  gap: 22rpx;
  border-top: 1rpx solid #edf1f5;
  background: #f8fafc;
  box-sizing: border-box;
}

.footer-link {
  color: #0f8f99;
  font-size: 26rpx;
  font-weight: 800;
}

.footer-line {
  width: 1rpx;
  height: 28rpx;
  background: #d7dee8;
}

.footer-tip {
  width: 100%;
  margin-top: 6rpx;
  color: #98a2b3;
  text-align: center;
  font-size: 22rpx;
}

.login-hero-text {
  box-sizing: border-box;
  padding-top: max(var(--login-safe-top, 0px), env(safe-area-inset-top, 0px));
}

.login-footer {
  padding-bottom: calc(40rpx + max(var(--login-safe-bottom, 0px), env(safe-area-inset-bottom, 0px)));
}

@media (min-width: 768px) {
  .login-page {
    max-width: 680px;
    margin: 0 auto;
    border-inline: 1px solid #e2e8f0;
  }
}

@media (min-width: 1024px) {
  .login-page {
    display: grid;
    grid-template-columns: minmax(0, 1.05fr) minmax(0, 1fr);
    grid-template-rows: 1fr auto;
    width: min(900px, calc(100% - 64px));
    max-width: none;
    min-height: 0;
    margin: max(48px, calc((100vh - 480px) / 2)) auto;
    border: 1px solid #e2e8f0;
    border-radius: 20px;
    overflow: hidden;
    box-shadow: 0 16px 40px rgba(23, 32, 51, 0.1);
  }

  .login-hero {
    height: 100%;
    min-height: 440px;
    grid-row: span 2;
  }

  .login-body {
    align-self: center;
    padding: 36px;
  }

  .login-footer {
    padding: 16px 22px;
  }
}
</style>
