<template>
  <UxShell title="收货地址" active-tab="profile" show-back>
    <view class="ux-content">
      <view class="ux-split-layout">
        <view class="ux-split-panel">
          <view class="ux-card">
            <text class="ux-section-title">{{ editingId ? '编辑地址' : '新增地址' }}</text>
            <view class="ux-field">
              <text class="ux-label">联系人</text>
              <input v-model="form.contactName" class="ux-input" placeholder="请输入联系人" />
            </view>
            <view class="ux-field">
              <text class="ux-label">手机号</text>
              <input v-model="form.phone" class="ux-input" placeholder="请输入手机号" />
            </view>
            <view class="address-grid">
              <input v-model="form.province" class="ux-input" placeholder="省份" />
              <input v-model="form.city" class="ux-input" placeholder="城市" />
              <input v-model="form.district" class="ux-input" placeholder="区县" />
            </view>
            <view class="ux-field">
              <text class="ux-label">详细地址</text>
              <input v-model="form.detail" class="ux-input" placeholder="请输入详细地址" />
            </view>
            <label class="default-row">
              <checkbox :checked="form.isDefault" color="#0f8f99" @click="form.isDefault = !form.isDefault" />
              <text>设为默认地址</text>
            </label>
            <view class="address-form-actions">
              <button class="ux-action-button" :loading="saving" @click="saveAddress">保存地址</button>
              <button v-if="editingId" class="ux-action-button ghost" @click="resetForm">取消编辑</button>
            </view>
          </view>
        </view>
        <view class="ux-split-panel">
          <view v-if="loading" class="empty-card">正在加载后端数据...</view>
          <view v-else-if="addresses.length === 0" class="empty-card">暂无收货地址</view>

          <view v-for="item in addresses" :key="item.id" class="address-card">
            <view class="ux-between address-head">
              <view class="address-copy">
                <text class="address-name">{{ item.contactName }} {{ item.phone }}</text>
                <text class="address-detail">{{ fullAddress(item) }}</text>
              </view>
              <text v-if="item.isDefault" class="default-badge">默认</text>
            </view>
            <view class="address-actions">
              <button class="mini-button" @click="editAddress(item)">编辑</button>
              <button class="mini-button danger" @click="removeAddress(item)">删除</button>
            </view>
          </view>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { onMounted, reactive, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import { createAddress, deleteAddress, fetchAddresses, updateAddress } from '../../services/businessApi'

const loading = ref(false)
const saving = ref(false)
const editingId = ref('')
const addresses = ref([])
const form = reactive(emptyForm())

onMounted(loadAddresses)

async function loadAddresses() {
  loading.value = true
  try {
    addresses.value = await fetchAddresses()
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

async function saveAddress() {
  if (!form.contactName.trim() || !form.phone.trim() || !form.detail.trim()) {
    uni.showToast({ title: '请填写联系人、手机号和详细地址', icon: 'none' })
    return
  }
  saving.value = true
  try {
    if (editingId.value) {
      await updateAddress(editingId.value, { ...form })
    } else {
      await createAddress({ ...form })
    }
    uni.showToast({ title: '已保存', icon: 'success' })
    resetForm()
    await loadAddresses()
  } catch (error) {
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    saving.value = false
  }
}

function editAddress(item) {
  editingId.value = item.id
  Object.assign(form, item)
}

function removeAddress(item) {
  uni.showModal({
    title: '删除地址',
    content: `删除 ${item.contactName} 的地址？`,
    confirmText: '删除',
    confirmColor: '#dc2626',
    success: async (res) => {
      if (!res.confirm) return
      try {
        await deleteAddress(item.id)
        await loadAddresses()
      } catch (error) {
        uni.showToast({ title: error.message || '删除失败', icon: 'none' })
      }
    }
  })
}

function resetForm() {
  editingId.value = ''
  Object.assign(form, emptyForm())
}

function emptyForm() {
  return {
    contactName: '',
    phone: '',
    province: '',
    city: '',
    district: '',
    detail: '',
    isDefault: false
  }
}

function fullAddress(item) {
  return [item.province, item.city, item.district, item.detail].filter(Boolean).join(' ')
}
</script>

<style scoped>
.address-grid {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 12rpx;
  margin-bottom: 18rpx;
}

.default-row {
  min-height: 66rpx;
  display: flex;
  align-items: center;
  gap: 10rpx;
  color: #172033;
  font-size: 25rpx;
}

.address-card,
.empty-card {
  margin-bottom: 22rpx;
  padding: 24rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
}

.empty-card {
  color: #697586;
  font-size: 26rpx;
}

.address-form-actions {
  display: flex;
  gap: 18rpx;
  margin-top: 16rpx;
}

.address-form-actions .ux-action-button {
  flex: 1;
  min-width: 0;
  margin: 0;
  padding: 0 12rpx;
}

.address-head {
  align-items: flex-start;
}

.address-copy {
  min-width: 0;
  overflow-wrap: anywhere;
}

.address-name {
  display: block;
  color: #172033;
  font-size: 28rpx;
  font-weight: 900;
}

.address-detail {
  display: block;
  margin-top: 8rpx;
  color: #697586;
  font-size: 24rpx;
  line-height: 1.45;
}

.default-badge {
  flex-shrink: 0;
  padding: 8rpx 14rpx;
  border-radius: 999rpx;
  background: #ecfeff;
  color: #0f8f99;
  font-size: 22rpx;
  font-weight: 800;
}

.address-actions {
  display: flex;
  gap: 14rpx;
  margin-top: 18rpx;
}

.mini-button {
  width: 120rpx;
  height: 62rpx;
  margin: 0;
  border-radius: 16rpx;
  background: #0f8f99;
  color: #ffffff;
  font-size: 24rpx;
  font-weight: 800;
}

.mini-button.danger {
  background: #dc2626;
}
</style>
