<template>
  <UxShell title="应用设置" active-tab="profile" show-back>
    <view class="ux-content">
      <view class="ux-grid-two">
        <view class="ux-card">
          <text class="ux-section-title">通知与隐私</text>
          <view class="setting-row">
            <view class="setting-copy">
              <text class="setting-title">消息通知</text>
              <text class="setting-desc">接收小车告警、扣费和系统消息</text>
            </view>
            <switch :checked="settings.notificationsEnabled" color="#0f8f99" @change="setBool('notificationsEnabled', $event)" />
          </view>
          <!-- #ifdef MP-WEIXIN -->
          <view class="setting-row">
            <view class="setting-copy">
              <text class="setting-title">微信服务通知</text>
              <text class="setting-desc">{{ subscriptionSummary }}</text>
            </view>
            <picker v-if="wechatTemplates.length" :range="wechatTemplates" range-key="title" :value="templateIndex" @change="selectTemplate">
              <view class="subscription-picker">
                <text>{{ wechatTemplates[templateIndex]?.title }}</text>
                <UxIcon name="chevron-right" :size="24" />
              </view>
            </picker>
            <button
              class="subscribe-button"
              :loading="subscribing"
              :disabled="subscribing || !wechatConfigured || !wechatTemplates.length"
              @click="subscribeWechat"
            >
              <UxIcon name="bell" :size="26" />
              <text>订阅</text>
            </button>
          </view>
          <text class="setting-desc permission-note">订阅后将绑定微信 OpenID，用于通过微信发送相应提醒。</text>
          <!-- #endif -->
          <!-- #ifdef APP-PLUS -->
          <view class="setting-row">
            <view class="setting-copy">
              <text class="setting-title">App 系统通知</text>
              <text class="setting-desc">{{ appPushSummary }}</text>
            </view>
            <button class="subscribe-button" :loading="appPushBusy" :disabled="appPushBusy" @click="changeAppPush">
              {{ appPushStatus?.bound ? '解除绑定' : '开启推送' }}
            </button>
          </view>
          <text class="setting-desc permission-note">启用后会使用 UniPush / 个推设备标识和设备信息发送系统通知。</text>
          <!-- #endif -->
          <!-- #ifdef H5 -->
          <view class="setting-row">
            <view class="setting-copy">
              <text class="setting-title">网页提醒</text>
              <text class="setting-desc">新消息通过站内通知显示</text>
            </view>
          </view>
          <!-- #endif -->
          <view class="setting-row">
            <view class="setting-copy">
              <text class="setting-title">隐私模式</text>
              <text class="setting-desc">隐藏部分个人资料展示</text>
            </view>
            <switch :checked="settings.privacyModeEnabled" color="#0f8f99" @change="setBool('privacyModeEnabled', $event)" />
          </view>
        </view>
        <view class="ux-card">
          <text class="ux-section-title">偏好</text>
          <picker :range="languageLabels" :value="languageIndex" @change="setLanguage">
            <view class="picker-row">
              <text>语言</text>
              <view class="picker-value">
                <text>{{ languageLabels[languageIndex] }}</text>
                <UxIcon name="chevron-right" :size="28" />
              </view>
            </view>
          </picker>
          <picker :range="themeLabels" :value="themeIndex" @change="setTheme">
            <view class="picker-row">
              <text>主题</text>
              <view class="picker-value">
                <text>{{ themeLabels[themeIndex] }}</text>
                <UxIcon name="chevron-right" :size="28" />
              </view>
            </view>
          </picker>
        </view>
      </view>
      <button class="ux-action-button ux-content-action" :loading="saving" @click="saveSettings">
        <UxIcon name="check" :size="30" />
        <text>保存设置</text>
      </button>
      <view class="ux-card legal-settings">
        <LegalLinks />
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, reactive, ref } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import LegalLinks from '../../components/uxbox/LegalLinks.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { fetchSettings, updateSettings } from '../../services/businessApi'
// #ifndef H5
import { fetchPushStatus, requestPushPermission } from '../../services/pushApi'
// #endif
// #ifdef APP-PLUS
import { unbindPushAccount } from '../../services/pushApi'
// #endif

const saving = ref(false)
// #ifdef MP-WEIXIN
const subscribing = ref(false)
const wechatConfigured = ref(false)
const wechatTemplates = ref([])
const templateIndex = ref(0)
// #endif
// #ifdef APP-PLUS
const appPushStatus = ref(null)
const appPushBusy = ref(false)
const appPushSummary = computed(() => {
  const state = appPushStatus.value
  if (!state) return '正在检查通知状态'
  if (state.bound) return state.permission.granted ? '当前设备已绑定' : '当前设备已绑定，系统通知已关闭'
  if (!state.configured) return '服务端未配置原生推送'
  return '当前设备未开启推送'
})
// #endif
const settings = reactive({
  notificationsEnabled: true,
  privacyModeEnabled: false,
  language: 'zh-CN',
  theme: 'light'
})
const languageLabels = ['简体中文', 'English']
const languageValues = ['zh-CN', 'en-US']
const themeLabels = ['浅色', '深色']
const themeValues = ['light', 'dark']
const languageIndex = computed(() => Math.max(0, languageValues.indexOf(settings.language)))
const themeIndex = computed(() => Math.max(0, themeValues.indexOf(settings.theme)))
// #ifdef MP-WEIXIN
const subscriptionSummary = computed(() => {
  if (!wechatConfigured.value) return '服务端未配置'
  const remaining = wechatTemplates.value.reduce(
    (sum, item) => sum + Number(item.remainingCount || 0),
    0
  )
  return remaining > 0 ? `剩余 ${remaining} 次可用提醒` : '当前没有可用订阅次数'
})
// #endif

onShow(() => {
  void loadSettings()
  // #ifdef MP-WEIXIN
  void loadWechatSubscriptions()
  // #endif
  // #ifdef APP-PLUS
  void loadAppPushStatus()
  // #endif
})

async function loadSettings() {
  try {
    Object.assign(settings, await fetchSettings())
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  }
}

// #ifdef MP-WEIXIN
async function loadWechatSubscriptions() {
  try {
    const data = await fetchPushStatus()
    wechatConfigured.value = Boolean(data.configured)
    wechatTemplates.value = data.templates || []
    if (!wechatTemplates.value[templateIndex.value]) templateIndex.value = 0
  } catch {
    wechatConfigured.value = false
    wechatTemplates.value = []
  }
}

function selectTemplate(event) {
  templateIndex.value = Number(event.detail.value)
}

async function subscribeWechat() {
  subscribing.value = true
  try {
    const selected = wechatTemplates.value[templateIndex.value]
    if (!selected) return
    const results = await requestPushPermission([selected])
    const accepted = Object.values(results).filter((status) => status === 'accept').length
    if (accepted && !settings.notificationsEnabled) {
      await updateSettings({ ...settings, notificationsEnabled: true })
      settings.notificationsEnabled = true
    }
    await loadWechatSubscriptions()
    uni.showToast({
      title: accepted > 0 ? `已订阅 ${accepted} 项` : '未新增订阅',
      icon: accepted > 0 ? 'success' : 'none'
    })
  } catch (error) {
    uni.showToast({ title: error.message || '订阅失败', icon: 'none' })
  } finally {
    subscribing.value = false
  }
}
// #endif

// #ifdef APP-PLUS
async function loadAppPushStatus() {
  appPushStatus.value = await fetchPushStatus()
}

async function changeAppPush() {
  appPushBusy.value = true
  try {
    if (appPushStatus.value?.bound) {
      await unbindPushAccount()
    } else {
      const result = await requestPushPermission()
      if (result?.openedSettings) return
    }
    await loadAppPushStatus()
  } catch (error) {
    uni.showToast({ title: error.message || '更新推送设置失败', icon: 'none' })
  } finally {
    appPushBusy.value = false
  }
}
// #endif

function setBool(key, event) {
  settings[key] = Boolean(event.detail.value)
}

function setLanguage(event) {
  settings.language = languageValues[Number(event.detail.value)] || 'zh-CN'
}

function setTheme(event) {
  settings.theme = themeValues[Number(event.detail.value)] || 'light'
}

async function saveSettings() {
  saving.value = true
  try {
    await updateSettings({ ...settings })
    uni.showToast({ title: '已保存', icon: 'success' })
  } catch (error) {
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    saving.value = false
  }
}
</script>

<style scoped>
.permission-note {
  margin-bottom: 16rpx;
}
.legal-settings {
  margin-top: 22rpx;
}

.setting-row,
.picker-row {
  min-height: 88rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 20rpx;
  border-top: 1rpx solid #edf1f5;
}

.setting-row switch {
  flex-shrink: 0;
}

.setting-title {
  display: block;
  color: #172033;
  font-size: 27rpx;
  font-weight: 800;
}

.setting-copy {
  flex: 1;
  min-width: 0;
}

.subscription-picker {
  display: flex;
  align-items: center;
  gap: 4rpx;
  color: #0f8f99;
  font-size: 23rpx;
}

.subscribe-button {
  width: 136rpx;
  height: 58rpx;
  min-height: 58rpx;
  margin: 0;
  padding: 0 18rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 8rpx;
  border: 1rpx solid #0f8f99;
  border-radius: 12rpx;
  background: #ffffff;
  color: #0f8f99;
  font-size: 23rpx;
  font-weight: 800;
  line-height: 1;
  box-sizing: border-box;
}

.subscribe-button[disabled] {
  border-color: #cbd5e1;
  color: #94a3b8;
}

.setting-desc {
  display: block;
  margin-top: 6rpx;
  color: #697586;
  font-size: 22rpx;
}

.picker-row {
  color: #172033;
  font-size: 27rpx;
  font-weight: 700;
}

.picker-value {
  display: flex;
  align-items: center;
  gap: 6rpx;
  color: #697586;
  font-size: 25rpx;
}
</style>
