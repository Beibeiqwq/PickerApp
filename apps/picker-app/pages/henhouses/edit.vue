<template>
  <UxShell title="编辑鸡房" active-tab="henhouse" show-back>
    <view class="ux-content ux-content-reading">
      <view v-if="loading" class="empty-card">正在加载后端数据...</view>

      <view v-else class="form-card">
        <view class="form-head">
          <text class="form-title">编辑鸡房信息</text>
          <text class="form-desc">修改后的信息将立即使用后端数据展示</text>
        </view>

        <view class="form-body">
          <view class="ux-field">
            <view class="ux-label">
              <UxIcon name="house" :size="28" />
              <text>鸡房名称 <text class="required">*</text></text>
            </view>
            <input v-model="form.name" class="ux-input" placeholder="请输入鸡房名称" />
          </view>
          <view class="ux-field">
            <view class="ux-label">
              <UxIcon name="pin" :size="28" />
              <text>位置</text>
            </view>
            <input v-model="form.location" class="ux-input" placeholder="请输入鸡房位置" />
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
              <text>描述信息</text>
            </view>
            <textarea
              v-model="form.remark"
              class="form-textarea"
              maxlength="200"
              placeholder="请输入鸡房描述信息"
            />
            <text class="field-hint">{{ form.remark.length }}/200</text>
          </view>

          <view class="form-actions">
            <button class="form-button ghost" @click="cancel">
              <UxIcon name="chevron-left" :size="30" />
              <text>取消</text>
            </button>
            <button class="form-button primary" :loading="submitting" @click="submit">
              <UxIcon name="check" :size="30" />
              <text>保存修改</text>
            </button>
          </view>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, onMounted, reactive, ref } from 'vue'
import { onLoad } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute, resolveUxImageUrl } from '../../data/uxbox'
import { fetchHenhouse, updateHenhouse, uploadHenhouseImage } from '../../services/businessApi'

const id = ref('')
const loading = ref(false)
const submitting = ref(false)
const uploadingImage = ref(false)
const form = reactive({
  name: '',
  location: '',
  imageUrl: '',
  remark: ''
})
const previewImageUrl = computed(() => resolveUxImageUrl(form.imageUrl))

onLoad((options) => {
  id.value = options.id || ''
})

onMounted(loadDetail)

async function loadDetail() {
  if (!id.value) return
  loading.value = true
  try {
    const result = await fetchHenhouse(id.value)
    const data = result.data || {}
    form.name = data.name || ''
    form.location = data.location || ''
    form.imageUrl = data.imageUrl || ''
    form.remark = data.remark || ''
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function cancel() {
  if (!id.value) {
    uni.navigateBack()
    return
  }
  uni.redirectTo({ url: `${getUxRoute('henhouse_details')}?id=${id.value}` })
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
    await updateHenhouse(id.value, { ...form })
    uni.showToast({ title: '已保存', icon: 'success' })
    uni.redirectTo({ url: `${getUxRoute('henhouse_details')}?id=${id.value}` })
  } catch (error) {
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    submitting.value = false
  }
}
</script>

<style>
.form-card,
.empty-card {
  margin-bottom: 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.form-card {
  overflow: hidden;
}

.empty-card {
  padding: 28rpx;
  color: #697586;
  font-size: 26rpx;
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
