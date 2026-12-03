<template>
  <UxShell title="功能开关" active-tab="profile" show-back>
    <view class="ux-content ux-content-reading">
      <view v-if="loading" class="ux-card"><text>正在加载功能开关…</text></view>
      <view v-else-if="loadError" class="ux-card">
        <text class="ux-section-desc">{{ loadError }}</text>
        <button v-if="loadErrorCanRetry" class="ux-action-button ghost" @click="loadFeatures">重试</button>
      </view>
      <view v-else class="ux-card feature-card">
        <view v-for="item in items" :key="item.key" class="feature-row">
          <view class="feature-copy">
            <text class="feature-label">{{ item.label }}</text>
            <text class="feature-desc">{{ item.description }}</text>
            <text v-if="item.locked" class="feature-state">已停用 · 待接入手机号验证</text>
            <text v-else-if="item.key === 'publicRegistration' && !canManagePublicRegistration" class="feature-state">
              仅默认客户的管理员可修改
            </text>
            <text v-else-if="savingKey === item.key" class="feature-state">正在保存…</text>
          </view>
          <switch
            :key="item.key + switchVersion"
            :checked="features[item.key] === true"
            :disabled="item.locked || Boolean(savingKey) || (item.key === 'publicRegistration' && !canManagePublicRegistration)"
            :aria-label="item.label"
            color="#0f8f99"
            @change="saveFeature(item.key, $event.detail.value)"
          />
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { ref } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import { fetchAdminFeatures, setAdminFeature } from '../../services/adminApi'
import { refreshCustomerFeatures } from '../../stores/features'

const items = [
  { key: 'simulatedRecharge', label: '模拟充值', description: '仅供功能测试，模拟支付的金额会计入账户余额。' },
  { key: 'publicRegistration', label: '公开注册', description: '允许访客通过手机号自助开通账号。' },
  { key: 'selfVehicleBinding', label: '车辆自助绑定', description: '允许用户使用绑定码将车辆绑定到自己的账号。' },
  { key: 'selfLeaseEditing', label: '自助修改租期', description: '允许用户设置或修改本人车辆的租赁截止日期。' },
  { key: 'selfPhoneChange', label: '自助换绑手机号', description: '允许用户变更登录手机号。', locked: true },
  { key: 'selfPasswordReset', label: '找回密码', description: '允许用户通过手机号验证重置登录密码。', locked: true }
]
const features = ref({})
const canManagePublicRegistration = ref(false)
const loading = ref(true)
const savingKey = ref('')
const loadError = ref('')
const loadErrorCanRetry = ref(true)
const switchVersion = ref(0)

onShow(loadFeatures)

async function loadFeatures() {
  if (savingKey.value) return
  loading.value = true
  loadError.value = ''
  try {
    const data = await fetchAdminFeatures()
    features.value = data.features
    canManagePublicRegistration.value = data.canManagePublicRegistration
  } catch (error) {
    loadError.value = error.message || '功能开关加载失败'
    loadErrorCanRetry.value = error.statusCode !== 403
  } finally {
    loading.value = false
  }
}

async function saveFeature(key, enabled) {
  if (savingKey.value) return
  savingKey.value = key
  try {
    const saved = await setAdminFeature(key, enabled)
    features.value[key] = saved.enabled
    void refreshCustomerFeatures()
    uni.showToast({ title: '设置已保存', icon: 'success' })
  } catch (error) {
    switchVersion.value += 1
    uni.showToast({ title: error.message || '设置保存失败', icon: 'none' })
  } finally {
    savingKey.value = ''
  }
}
</script>

<style scoped>
.feature-card {
  padding-top: 0;
  padding-bottom: 0;
}

.feature-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 24rpx;
  padding: 24rpx 0;
  border-bottom: 1rpx solid #e2e8f0;
}

.feature-row:last-child {
  border-bottom: 0;
}

.feature-row switch {
  flex-shrink: 0;
  margin: 0;
}

.feature-copy {
  min-width: 0;
}

.feature-label,
.feature-desc,
.feature-state {
  display: block;
}

.feature-label {
  color: #172033;
  font-size: 30rpx;
  font-weight: 800;
}

.feature-desc,
.feature-state {
  margin-top: 6rpx;
  color: #697586;
  font-size: 24rpx;
  line-height: 1.45;
}
</style>
