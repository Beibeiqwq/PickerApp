<template>
  <UxShell title="发布公告" active-tab="message" show-back>
    <view class="ux-content ux-content-reading announcement-content">
      <view class="announcement-form">
        <text class="form-title">公告内容</text>
        <input
          v-model="form.title"
          class="form-input"
          maxlength="120"
          placeholder="公告标题"
        />
        <view class="textarea-wrap">
          <textarea
            v-model="form.content"
            class="form-textarea"
            maxlength="500"
            placeholder="填写公告正文"
          />
          <text class="content-count">{{ form.content.length }}/500</text>
        </view>
        <button class="publish-button" :loading="publishing" @click="confirmPublish">
          <UxIcon name="message" :size="28" />
          <text>立即发布</text>
        </button>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { reactive, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { publishAnnouncement } from '../../services/adminApi'

const publishing = ref(false)
const form = reactive({ title: '', content: '' })

function confirmPublish() {
  const title = form.title.trim()
  const content = form.content.trim()
  if (!title || !content) {
    uni.showToast({ title: '请填写公告标题和正文', icon: 'none' })
    return
  }

  uni.showModal({
    title: '确认发布公告',
    content: '公告将发送给全部活跃账号。',
    success: (result) => {
      if (result.confirm) handlePublish(title, content)
    }
  })
}

async function handlePublish(title, content) {
  if (publishing.value) return
  publishing.value = true
  try {
    const result = await publishAnnouncement({ title, content })
    uni.showToast({ title: `已发送给 ${result.recipientCount || 0} 个账号`, icon: 'none' })
    form.title = ''
    form.content = ''
  } catch (error) {
    uni.showToast({ title: error.message || '发布失败', icon: 'none' })
  } finally {
    publishing.value = false
  }
}
</script>

<style>
.announcement-content {
  width: 100%;
  margin: 0 auto;
  box-sizing: border-box;
}

.announcement-form {
  padding: 28rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-sizing: border-box;
}

.form-title {
  display: block;
  margin-bottom: 20rpx;
  color: #172033;
  font-size: 30rpx;
  font-weight: 900;
}

.form-input,
.form-textarea {
  width: 100%;
  border: 1rpx solid #d7dee8;
  border-radius: 12rpx;
  background: #f8fafc;
  color: #172033;
  font-size: 27rpx;
  box-sizing: border-box;
}

.form-input {
  height: 84rpx;
  padding: 0 20rpx;
}

.textarea-wrap {
  position: relative;
  margin-top: 18rpx;
}

.form-textarea {
  min-height: 300rpx;
  padding: 20rpx 20rpx 52rpx;
  line-height: 1.5;
}

.content-count {
  position: absolute;
  right: 18rpx;
  bottom: 16rpx;
  color: #98a2b3;
  font-size: 22rpx;
}

.publish-button {
  width: 100%;
  height: 84rpx;
  margin: 22rpx 0 0;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10rpx;
  border-radius: 16rpx;
  background: #0f8f99;
  color: #ffffff;
  font-size: 28rpx;
  font-weight: 900;
}
</style>
