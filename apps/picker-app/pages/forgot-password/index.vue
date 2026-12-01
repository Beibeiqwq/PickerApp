<template>
  <UxShell title="忘记密码" show-back>
    <view class="ux-content ux-auth-layout">
      <view class="ux-auth-hero">
        <image :src="UX_IMAGES.loginHero" mode="aspectFill" />
        <text>智捡管家</text>
      </view>
      <view class="ux-card">
        <text class="ux-section-title">找回密码</text>
        <view class="ux-field">
          <text class="ux-label">手机号</text>
          <input v-model="form.phone" class="ux-input" placeholder="请输入注册手机号" />
        </view>
        <view class="ux-field code-field">
          <view class="code-input">
            <text class="ux-label">验证码</text>
            <input v-model="form.code" class="ux-input" placeholder="请输入验证码" />
          </view>
          <button class="code-button" :loading="sending" @click="sendCode">发送验证码</button>
        </view>
        <view class="ux-field">
          <text class="ux-label">新密码</text>
          <input v-model="form.password" class="ux-input" password placeholder="请输入新密码" />
        </view>
        <button class="ux-action-button" :loading="submitting" @click="submit">重置密码</button>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { UX_IMAGES } from '../../data/uxbox'
import { reactive, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import { getUxRoute } from '../../data/uxbox'
import { confirmPasswordReset, requestPasswordResetCode } from '../../services/businessApi'

const sending = ref(false)
const submitting = ref(false)
const form = reactive({
  phone: '',
  code: '',
  password: ''
})

async function sendCode() {
  if (!form.phone.trim()) {
    uni.showToast({ title: '请输入手机号', icon: 'none' })
    return
  }
  sending.value = true
  try {
    const result = await requestPasswordResetCode(form.phone)
    const title = result.debugCode ? `验证码 ${result.debugCode}` : '验证码已发送'
    uni.showToast({ title, icon: 'none' })
  } catch (error) {
    uni.showToast({ title: error.message || '发送失败', icon: 'none' })
  } finally {
    sending.value = false
  }
}

async function submit() {
  if (!form.phone.trim() || !form.code.trim() || !form.password) {
    uni.showToast({ title: '请完整填写信息', icon: 'none' })
    return
  }
  submitting.value = true
  try {
    await confirmPasswordReset({ ...form })
    uni.showToast({ title: '密码已重置', icon: 'success' })
    uni.redirectTo({ url: getUxRoute('login_page') })
  } catch (error) {
    uni.showToast({ title: error.message || '重置失败', icon: 'none' })
  } finally {
    submitting.value = false
  }
}
</script>

<style>
.code-field {
  display: flex;
  align-items: flex-end;
  gap: 16rpx;
}

.code-input {
  flex: 1;
}

.code-button {
  width: 180rpx;
  height: 84rpx;
  margin: 0;
  border-radius: 16rpx;
  background: #0f8f99;
  color: #ffffff;
  font-size: 24rpx;
  font-weight: 800;
}
</style>
