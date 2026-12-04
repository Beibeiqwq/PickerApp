<template>
  <UxShell title="用户注册" show-back>
    <view class="ux-content ux-auth-layout">
      <view class="ux-auth-hero">
        <image :src="UX_IMAGES.loginHero" mode="aspectFill" />
        <text>智捡管家</text>
      </view>
      <view v-if="registrationFailed" class="ux-card">
        <text class="ux-section-desc">无法读取注册状态</text>
        <button class="ux-action-button ghost" @click="loadRegistrationStatus">重试</button>
      </view>
      <view v-else-if="registrationEnabled !== true" class="ux-card">
        <text>{{ registrationEnabled === false ? '公开注册已关闭，请联系管理员开户' : '正在读取注册状态…' }}</text>
      </view>
      <view v-else class="ux-card">
        <text class="register-title">创建智捡管家账号</text>
        <text class="ux-section-desc">手机号用作登录账号，邮箱选填。</text>

        <view class="ux-field">
          <text class="ux-label">昵称</text>
          <input v-model="form.displayName" class="ux-input" placeholder="请输入昵称" />
        </view>
        <view class="ux-field">
          <text class="ux-label">手机号</text>
          <input v-model="form.phone" class="ux-input" type="number" maxlength="11" placeholder="请输入手机号" />
        </view>
        <view class="ux-field">
          <text class="ux-label">密码</text>
          <input v-model="form.password" class="ux-input" password placeholder="请输入密码" />
        </view>
        <view class="ux-field">
          <text class="ux-label">邮箱</text>
          <input v-model="form.email" class="ux-input" placeholder="选填" />
        </view>

        <view class="agreement">
          <checkbox-group @change="agreed = $event.detail.value.includes('agree')">
            <checkbox id="register-agreement" value="agree" :checked="agreed" color="#0f8f99" aria-label="我已阅读并同意用户服务协议和隐私政策" />
          </checkbox-group>
          <view class="agreement-copy">
            <label for="register-agreement">我已阅读并同意</label>
            <navigator class="agreement-link" :url="getUxRoute('service_agreement')">《用户服务协议》</navigator>
            <text>和</text>
            <navigator class="agreement-link" :url="getUxRoute('privacy_policy')">《隐私政策》</navigator>
          </view>
        </view>
        <button class="ux-action-button" :loading="loading" @click="handleRegister">注册并登录</button>
      </view>
      <view v-if="registrationEnabled !== true" class="ux-card"><LegalLinks /></view>
    </view>
  </UxShell>
</template>

<script setup>
import { getUxRoute, UX_IMAGES } from '../../data/uxbox'
import { reactive, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import LegalLinks from '../../components/uxbox/LegalLinks.vue'
import { register } from '../../services/authApi'
import { useRegistrationStatus } from '../../stores/features'
import { takePushTarget } from '../../utils/navigation'

const { registrationEnabled, registrationFailed, loadRegistrationStatus } = useRegistrationStatus()
const loading = ref(false)
const agreed = ref(false)
const form = reactive({
  displayName: '',
  phone: '',
  password: '',
  email: ''
})
const phonePattern = /^\d{11}$/

async function handleRegister() {
  if (loading.value || !registrationEnabled.value) return
  if (!agreed.value) {
    uni.showToast({ title: '请先阅读隐私政策并同意用户服务协议', icon: 'none' })
    return
  }
  if (!form.displayName || !form.phone || !form.password) {
    uni.showToast({ title: '昵称、手机号和密码必填', icon: 'none' })
    return
  }
  const phone = form.phone.trim()
  if (!phonePattern.test(phone)) {
    uni.showToast({ title: '手机号必须为11位数字', icon: 'none' })
    return
  }

  loading.value = true
  try {
    await register({ ...form, phone })
    uni.reLaunch({ url: takePushTarget() || '/pages/home/index' })
  } catch (error) {
    if (error.statusCode === 403) void loadRegistrationStatus()
    uni.showToast({ title: error.message || '注册失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}
</script>

<style>
.register-title {
  display: block;
  margin-bottom: 12rpx;
  font-size: 38rpx;
  font-weight: 900;
  color: #172033;
}
.agreement {
  display: flex;
  align-items: center;
  gap: 12rpx;
  margin: 18rpx 0 24rpx;
}
.agreement checkbox-group {
  flex-shrink: 0;
}
.agreement-copy {
  color: #39475b;
  font-size: 25rpx;
  line-height: 1.5;
}
.agreement-link {
  display: inline-block;
  color: #096a74;
  font-weight: 700;
  text-decoration: underline;
}
</style>
