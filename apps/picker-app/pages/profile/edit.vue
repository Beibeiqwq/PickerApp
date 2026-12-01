<template>
  <UxShell title="编辑资料" active-tab="profile" show-back>
    <view class="ux-content ux-content-reading">
      <view class="ux-card">
        <text class="ux-section-title">基础信息</text>

        <view class="readonly-row">
          <text class="readonly-label">用户ID</text>
          <text class="readonly-value">{{ profileId || '-' }}</text>
        </view>

        <view class="ux-field">
          <text class="ux-label">昵称</text>
          <input v-model="form.displayName" class="ux-input" placeholder="请输入昵称" />
        </view>
        <view class="ux-field">
          <text class="ux-label">登录账号（手机号）</text>
          <input v-model="form.phone" class="ux-input" type="number" placeholder="请输入手机号" />
        </view>
        <view v-if="phoneChanged" class="ux-field">
          <text class="ux-label">验证码</text>
          <view class="code-row">
            <input v-model="form.phoneCode" class="ux-input code-input" type="number" placeholder="请输入验证码" />
            <button class="code-button" :loading="sendingCode" @click="handleSendCode">获取验证码</button>
          </view>
        </view>
        <view class="ux-field">
          <text class="ux-label">邮箱（选填）</text>
          <input v-model="form.email" class="ux-input" placeholder="请输入邮箱" />
        </view>

        <button class="ux-action-button" :loading="saving" @click="handleSave">
          <UxIcon name="check" :size="30" />
          <text>保存资料</text>
        </button>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, onMounted, reactive, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { fetchProfile, requestPhoneCode, updateProfile } from '../../services/profileApi'

const saving = ref(false)
const sendingCode = ref(false)
const profileId = ref('')
const originalPhone = ref('')
const form = reactive({
  displayName: '',
  phone: '',
  phoneCode: '',
  email: ''
})
const phoneChanged = computed(() => form.phone !== originalPhone.value)

onMounted(loadProfile)

async function loadProfile() {
  try {
    const profile = await fetchProfile()
    profileId.value = profile.id || ''
    form.displayName = profile.displayName || ''
    form.phone = profile.phone || ''
    originalPhone.value = profile.phone || ''
    form.phoneCode = ''
    form.email = profile.email || ''
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  }
}

async function handleSave() {
  if (!form.displayName || !form.phone) {
    uni.showToast({ title: '昵称和手机号必填', icon: 'none' })
    return
  }
  if (phoneChanged.value && !form.phoneCode) {
    uni.showToast({ title: '请填写验证码', icon: 'none' })
    return
  }

  saving.value = true
  try {
    await updateProfile({
      displayName: form.displayName,
      phone: form.phone,
      phoneCode: form.phoneCode,
      email: form.email
    })
    uni.showToast({ title: '已保存', icon: 'success' })
    setTimeout(() => {
      uni.navigateBack()
    }, 500)
  } catch (error) {
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    saving.value = false
  }
}

async function handleSendCode() {
  if (!form.phone) {
    uni.showToast({ title: '请先填写手机号', icon: 'none' })
    return
  }

  sendingCode.value = true
  try {
    const data = await requestPhoneCode(form.phone)
    const codeText = data.debugCode ? `验证码：${data.debugCode}` : data.message || '验证码已发送'
    uni.showModal({
      title: '验证码',
      content: codeText,
      showCancel: false
    })
  } catch (error) {
    uni.showToast({ title: error.message || '获取失败', icon: 'none' })
  } finally {
    sendingCode.value = false
  }
}
</script>

<style>
.readonly-row {
  min-height: 84rpx;
  margin-bottom: 18rpx;
  padding: 0 20rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 20rpx;
  background: #f8fafc;
  box-sizing: border-box;
}

.readonly-label {
  color: #697586;
  font-size: 25rpx;
  font-weight: 700;
}

.readonly-value {
  color: #172033;
  font-size: 26rpx;
  font-weight: 800;
  text-align: right;
}

.code-row {
  display: flex;
  align-items: center;
  gap: 14rpx;
}

.code-input {
  flex: 1;
  min-width: 0;
}

.code-button {
  width: 178rpx;
  height: 84rpx;
  flex-shrink: 0;
  margin: 0;
  border-radius: 16rpx;
  background: #0f8f99;
  color: #ffffff;
  font-size: 24rpx;
  font-weight: 800;
}
</style>
