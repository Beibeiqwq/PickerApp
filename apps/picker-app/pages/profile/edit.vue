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
        <view class="readonly-row">
          <text class="readonly-label">登录账号（手机号）</text>
          <text class="readonly-value">{{ phone || '—' }}</text>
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
import { onMounted, reactive, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { fetchProfile, updateProfile } from '../../services/profileApi'

const saving = ref(false)
const profileId = ref('')
const phone = ref('')
const form = reactive({
  displayName: '',
  email: ''
})

onMounted(loadProfile)

async function loadProfile() {
  try {
    const profile = await fetchProfile()
    profileId.value = profile.id || ''
    form.displayName = profile.displayName || ''
    phone.value = profile.phone || ''
    form.email = profile.email || ''
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  }
}

async function handleSave() {
  if (saving.value) return
  if (!form.displayName.trim()) {
    uni.showToast({ title: '昵称必填', icon: 'none' })
    return
  }

  saving.value = true
  try {
    await updateProfile({ ...form })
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
</style>
