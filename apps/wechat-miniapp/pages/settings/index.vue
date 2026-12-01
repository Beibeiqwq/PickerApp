<template>
  <UxShell title="应用设置" active-tab="profile" show-back>
    <view class="ux-content">
      <view class="ux-card">
        <text class="ux-section-title">通知与隐私</text>
        <view class="setting-row">
          <view>
            <text class="setting-title">微信消息通知</text>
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
          <button
            class="subscribe-button"
            :loading="subscribing"
            :disabled="subscribing || !wechatConfigured"
            @click="subscribeWechat"
          >
            <UxIcon name="bell" :size="26" />
            <text>订阅</text>
          </button>
        </view>
        <!-- #endif -->
        <view class="setting-row">
          <view>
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

      <button class="ux-action-button" :loading="saving" @click="saveSettings">
        <UxIcon name="check" :size="30" />
        <text>保存设置</text>
      </button>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, onMounted, reactive, ref } from 'vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { fetchSettings, updateSettings } from '../../services/businessApi'
import { fetchWechatSubscriptions, requestWechatSubscriptions } from '../../services/wechatApi'

const saving = ref(false)
const subscribing = ref(false)
const wechatConfigured = ref(true)
const wechatTemplates = ref([])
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
const subscriptionSummary = computed(() => {
  if (!wechatConfigured.value) return '服务端未配置'
  const remaining = wechatTemplates.value.reduce(
    (sum, item) => sum + Number(item.remainingCount || 0),
    0
  )
  return remaining > 0 ? `剩余 ${remaining} 次可用提醒` : '当前没有可用订阅次数'
})

onMounted(loadPage)

async function loadPage() {
  await Promise.all([loadSettings(), loadWechatSubscriptions()])
}

async function loadSettings() {
  try {
    Object.assign(settings, await fetchSettings())
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  }
}

async function loadWechatSubscriptions() {
  // #ifdef MP-WEIXIN
  try {
    const data = await fetchWechatSubscriptions()
    wechatConfigured.value = data.configured !== false
    wechatTemplates.value = data.templates || []
  } catch {
    wechatTemplates.value = []
  }
  // #endif
}

async function subscribeWechat() {
  subscribing.value = true
  try {
    if (!settings.notificationsEnabled) {
      settings.notificationsEnabled = true
      await updateSettings({ ...settings })
    }
    const results = await requestWechatSubscriptions()
    const accepted = Object.values(results).filter((status) => status === 'accept').length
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

<style>
.setting-row,
.picker-row {
  min-height: 88rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 20rpx;
  border-top: 1rpx solid #edf1f5;
}

.setting-row:first-of-type,
.picker-row:first-of-type {
  border-top: 0;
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
