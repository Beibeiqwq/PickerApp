<template>
  <UxShell
    :title="pageConfig.title"
    :show-back="pageConfig.showBack"
    :active-tab="pageConfig.activeTab || ''"
    :right-text="pageConfig.rightText || ''"
    @right-click="handleRightClick"
  >
    <view class="ux-content">
      <template v-for="(section, sectionIndex) in pageConfig.sections" :key="sectionIndex">
        <view v-if="section.type === 'hero'" class="ux-hero-card">
          <image class="ux-hero-image" :src="section.image" mode="aspectFill" />
          <view class="ux-hero-mask"></view>
          <view class="ux-hero-content">
            <text class="ux-eyebrow light">{{ section.eyebrow }}</text>
            <text class="ux-hero-title">{{ section.title }}</text>
            <text class="ux-hero-subtitle">{{ section.subtitle }}</text>
            <view class="ux-badge-row">
              <text v-for="badge in section.badges" :key="badge" class="ux-badge light">{{ badge }}</text>
            </view>
          </view>
        </view>

        <view v-else-if="section.type === 'metrics'" class="ux-metric-grid">
          <view v-for="item in section.items" :key="item.label" class="ux-metric-card">
            <text class="ux-metric-value">{{ item.value }}</text>
            <text class="ux-metric-label">{{ item.label }}</text>
          </view>
        </view>

        <view v-else-if="section.type === 'actions'" class="ux-card">
          <button
            v-for="item in section.items"
            :key="item.label"
            class="ux-action-button"
            :class="{ ghost: !item.primary }"
            @click="goAction(item)"
          >
            <UxIcon :name="item.icon || (item.primary ? 'check' : 'chevron-right')" :size="30" />
            <text>{{ item.label }}</text>
          </button>
        </view>

        <view v-else-if="section.type === 'summary' || section.type === 'result'" class="ux-summary-card" :class="section.tone">
          <view class="ux-result-icon">
            <UxIcon :name="section.type === 'result' ? 'check' : 'alert'" :size="44" />
          </view>
          <text class="ux-summary-title">{{ section.title }}</text>
          <text class="ux-summary-value">{{ section.value }}</text>
          <text class="ux-summary-desc">{{ section.description }}</text>
        </view>

        <view v-else-if="section.type === 'info'" class="ux-card">
          <text class="ux-section-title">{{ section.title }}</text>
          <view class="ux-info-list">
            <view v-for="row in section.rows" :key="row[0]" class="ux-info-row">
              <text class="ux-info-label">{{ row[0] }}</text>
              <text class="ux-info-value">{{ row[1] }}</text>
            </view>
          </view>
        </view>

        <view v-else-if="section.type === 'timeline'" class="ux-card">
          <text class="ux-section-title">{{ section.title }}</text>
          <view class="ux-timeline">
            <view v-for="item in section.items" :key="item[0] + item[1]" class="ux-timeline-row">
              <text class="ux-dot"></text>
              <view>
                <text class="ux-timeline-title">{{ item[1] }}</text>
                <text class="ux-timeline-time">{{ item[0] }}</text>
              </view>
            </view>
          </view>
        </view>

        <view v-else-if="section.type === 'form'" class="ux-card">
          <text class="ux-section-title">{{ section.title }}</text>
          <text v-if="section.description" class="ux-section-desc">{{ section.description }}</text>
          <view v-for="field in section.fields" :key="field.key" class="ux-field">
            <text class="ux-label">{{ field.label }}</text>
            <input
              v-model="formState[field.key]"
              class="ux-input"
              :password="field.password"
              :placeholder="field.placeholder || field.value || ''"
            />
          </view>
          <button class="ux-action-button" @click="submitForm(section)">
            <UxIcon name="check" :size="30" />
            <text>{{ section.submitText || '保存' }}</text>
          </button>
        </view>

        <view v-else-if="section.type === 'settings'" class="ux-card">
          <text class="ux-section-title">{{ section.title }}</text>
          <view class="ux-info-list">
            <view v-for="item in section.items" :key="item[0]" class="ux-info-row" @click="showPending(item[0])">
              <text class="ux-info-label">{{ item[0] }}</text>
              <view class="ux-info-value ux-inline-icon-text">
                <text>{{ item[1] }}</text>
                <UxIcon name="chevron-right" :size="28" />
              </view>
            </view>
          </view>
        </view>
      </template>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, reactive, watch } from 'vue'
import UxShell from './UxShell.vue'
import UxIcon from './UxIcon.vue'
import { UX_GENERIC_PAGES, getUxRoute } from '../../data/uxbox'

const props = defineProps({
  pageId: {
    type: String,
    required: true
  },
  override: {
    type: Object,
    default: () => ({})
  }
})

const formState = reactive({})
const pageConfig = computed(() => ({
  ...(UX_GENERIC_PAGES[props.pageId] || {}),
  ...props.override
}))

watch(
  pageConfig,
  (config) => {
    ;(config.sections || []).forEach((section) => {
      if (section.type !== 'form') return
      ;(section.fields || []).forEach((field) => {
        formState[field.key] = field.value || ''
      })
    })
  },
  { immediate: true }
)

function goAction(action) {
  if (action.pageId) {
    uni.navigateTo({ url: getUxRoute(action.pageId) })
    return
  }
  if (action.toast) {
    uni.showToast({ title: action.toast, icon: 'none' })
  }
}

function submitForm(section) {
  uni.showToast({ title: section.toast || '已保存', icon: 'success' })
}

function showPending(name) {
  uni.showToast({ title: `${name}待接入`, icon: 'none' })
}

function handleRightClick() {
  if (pageConfig.value.rightPageId) {
    uni.navigateTo({ url: getUxRoute(pageConfig.value.rightPageId) })
  }
}
</script>
