<template>
  <UxShell title="添加鸡房" active-tab="henhouse" show-back>
    <view class="ux-content ux-content-reading">
      <view class="form-card">
        <view class="form-head">
          <text class="form-title">新增鸡房</text>
          <text class="form-desc">填写鸡房信息完成注册</text>
        </view>

        <view class="form-body">
          <view class="ux-field">
            <view class="ux-label">
              <UxIcon name="house" :size="28" />
              <text>鸡房名称 <text class="required">*</text></text>
            </view>
            <input v-model="form.name" class="ux-input" placeholder="例如：一号鸡房" />
          </view>
          <view class="ux-field">
            <view class="ux-label">
              <UxIcon name="pin" :size="28" />
              <text>鸡房位置</text>
            </view>
            <input v-model="form.location" class="ux-input" placeholder="例如：北郊生态农场 A 区" />
          </view>
          <view class="ux-field">
            <view class="ux-label">
              <UxIcon name="image" :size="28" />
              <text>鸡房图片</text>
            </view>
            <text class="ux-section-desc">选图后会上传。知道图片链接的人可以访问，请勿上传含个人隐私的照片。</text>
            <view class="image-upload-card" @click="chooseImage">
              <image v-if="previewImageUrl" class="image-preview" :src="previewImageUrl" mode="aspectFill" />
              <view v-else class="image-empty">
                <UxIcon name="image" :size="52" />
                <text>选择相册或拍照上传</text>
              </view>
              <view v-if="uploadingImage" class="image-mask">上传中...</view>
            </view>
            <view class="image-actions">
              <button class="image-button" :disabled="uploadingImage" @click.stop="chooseImage">
                {{ form.imageUrl ? '重新选择' : '选择图片' }}
              </button>
              <button v-if="form.imageUrl" class="image-button danger" :disabled="uploadingImage" @click.stop="removeImage">
                移除图片
              </button>
            </view>
          </view>
          <view class="ux-field">
            <view class="ux-label">
              <UxIcon name="note" :size="28" />
              <text>鸡房描述</text>
            </view>
            <textarea
              v-model="form.remark"
              class="form-textarea"
              maxlength="200"
              placeholder="输入鸡房的相关描述信息（可选）"
            />
            <text class="field-hint">{{ form.remark.length }}/200</text>
          </view>

          <view class="hint-card">
            <view class="hint-icon">
              <UxIcon name="info" :size="24" />
            </view>
            <text class="hint-text">添加鸡房后，可以在鸡房详情中绑定和配置捡蛋小车。</text>
          </view>

          <view class="form-actions">
            <button class="form-button ghost" @click="cancel">
              <UxIcon name="chevron-left" :size="30" />
              <text>取消</text>
            </button>
            <button class="form-button primary" :loading="submitting" @click="submit">
              <UxIcon name="plus" :size="30" />
              <text>保存</text>
            </button>
          </view>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, reactive, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute, resolveUxImageUrl } from '../../data/uxbox'
import { createHenhouse, uploadHenhouseImage } from '../../services/businessApi'

const submitting = ref(false)
const uploadingImage = ref(false)
const form = reactive({
  name: '',
  location: '',
  imageUrl: '',
  remark: ''
})
const previewImageUrl = computed(() => resolveUxImageUrl(form.imageUrl))

function cancel() {
  uni.navigateBack({
    fail: () => {
      uni.redirectTo({ url: getUxRoute('henhouse_management') })
    }
  })
}

function chooseImage() {
  if (uploadingImage.value) return
  uni.chooseImage({
    count: 1,
    sizeType: ['compressed'],
    sourceType: ['album', 'camera'],
    success: async (res) => {
      const filePath = res.tempFilePaths?.[0]
      if (!filePath) return
      uploadingImage.value = true
      try {
        const result = await uploadHenhouseImage(filePath)
        form.imageUrl = result.url || result.relativeUrl || ''
        uni.showToast({ title: '图片已上传', icon: 'success' })
      } catch (error) {
        uni.showToast({ title: error.message || '上传失败', icon: 'none' })
      } finally {
        uploadingImage.value = false
      }
    }
  })
}

function removeImage() {
  form.imageUrl = ''
}

async function submit() {
  if (uploadingImage.value) {
    uni.showToast({ title: '图片上传中，请稍后', icon: 'none' })
    return
  }
  if (!form.name.trim()) {
    uni.showToast({ title: '请输入鸡房名称', icon: 'none' })
    return
  }
  submitting.value = true
  try {
    const result = await createHenhouse({ ...form })
    uni.showToast({ title: '已保存', icon: 'success' })
    uni.redirectTo({ url: `${getUxRoute('henhouse_details')}?id=${result.id}` })
  } catch (error) {
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    submitting.value = false
  }
}
</script>

<style>
.form-card {
  margin-bottom: 22rpx;
  overflow: hidden;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.form-head {
  padding: 28rpx 28rpx 18rpx;
}

.form-title {
  display: block;
  color: #172033;
  font-size: 38rpx;
  font-weight: 900;
  line-height: 1.2;
}

.form-desc {
  display: block;
  margin-top: 10rpx;
  color: #697586;
  font-size: 24rpx;
}

.form-body {
  padding: 0 28rpx 28rpx;
}

.required {
  color: #dc2626;
}

.form-textarea {
  width: 100%;
  min-height: 176rpx;
  padding: 20rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  background: #ffffff;
  color: #172033;
  font-size: 28rpx;
  line-height: 1.5;
  box-sizing: border-box;
}

.field-hint {
  display: block;
  margin-top: 8rpx;
  color: #697586;
  font-size: 22rpx;
}

.image-upload-card {
  position: relative;
  height: 284rpx;
  overflow: hidden;
  border: 1rpx dashed #99d8df;
  border-radius: 24rpx;
  background: #ecfeff;
}

.image-preview,
.image-empty {
  width: 100%;
  height: 100%;
}

.image-empty {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 14rpx;
  color: #0f8f99;
  font-size: 25rpx;
  font-weight: 800;
}

.image-mask {
  position: absolute;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  display: flex;
  align-items: center;
  justify-content: center;
  background: rgba(15, 23, 42, 0.42);
  color: #ffffff;
  font-size: 26rpx;
  font-weight: 900;
}

.image-actions {
  display: flex;
  gap: 14rpx;
  margin-top: 14rpx;
}

.image-button {
  min-width: 168rpx;
  height: 64rpx;
  margin: 0;
  padding: 0 22rpx;
  border: 1rpx solid #99d8df;
  border-radius: 999rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: #ffffff;
  color: #0f8f99;
  font-size: 24rpx;
  font-weight: 900;
  line-height: 1;
}

.image-button.danger {
  border-color: #fecaca;
  color: #dc2626;
}

.image-button[disabled] {
  color: #94a3b8;
  border-color: #e2e8f0;
}

.hint-card {
  margin: 8rpx 0 24rpx;
  padding: 18rpx;
  display: flex;
  gap: 12rpx;
  border: 1rpx solid #ccfbf1;
  border-radius: 16rpx;
  background: #f0fdfa;
}

.hint-icon {
  width: 28rpx;
  height: 28rpx;
  border-radius: 14rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  background: #0f8f99;
  color: #ffffff;
}

.hint-text {
  flex: 1;
  min-width: 0;
  color: #475569;
  font-size: 23rpx;
  line-height: 1.45;
}

.form-actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18rpx;
  padding-top: 20rpx;
  border-top: 1rpx solid #edf1f5;
}

.form-button {
  min-height: 88rpx;
  margin: 0;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10rpx;
  font-size: 28rpx;
  font-weight: 900;
}

.form-button.primary {
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
}

.form-button.ghost {
  border: 1rpx solid #d7dee8;
  background: #ffffff;
  color: #172033;
}
</style>
