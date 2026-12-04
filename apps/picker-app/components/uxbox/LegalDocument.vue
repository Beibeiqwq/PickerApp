<template>
  <UxShell :title="title" show-back>
    <view class="ux-content ux-content-reading">
      <view class="ux-card legal-document">
        <text class="legal-date">更新及生效日期 {{ updatedOn }}</text>
        <view
          v-for="section in sections"
          :key="section.title"
          class="legal-section"
          :class="{ 'legal-important': section.important }"
        >
          <text class="legal-heading" role="heading" aria-level="2">{{ section.title }}</text>
          <text v-for="paragraph in section.paragraphs" :key="paragraph" class="legal-paragraph" selectable>
            {{ paragraph }}
          </text>
          <view v-for="entry in section.entries" :key="entry.title" class="legal-entry">
            <text class="legal-entry-title">{{ entry.title }}</text>
            <text class="legal-paragraph" selectable>{{ entry.text }}</text>
            <!-- #ifdef H5 -->
            <a v-if="entry.url" class="legal-link" :href="entry.url" target="_blank" rel="noopener noreferrer">第三方隐私说明</a>
            <!-- #endif -->
            <!-- #ifndef H5 -->
            <button v-if="entry.url" class="legal-copy" @click="copyLink(entry.url)">复制第三方隐私说明链接</button>
            <!-- #endif -->
          </view>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import UxShell from './UxShell.vue'
import { LEGAL_UPDATED_ON } from '../../data/legal'

defineProps({
  title: { type: String, required: true },
  updatedOn: { type: String, default: LEGAL_UPDATED_ON },
  sections: { type: Array, required: true }
})

// #ifndef H5
function copyLink(url) {
  uni.setClipboardData({ data: url })
}
// #endif
</script>

<style scoped>
.legal-document {
  margin-bottom: 24rpx;
  padding: 32rpx;
}
.legal-date {
  color: #56647a;
  font-size: 24rpx;
}
.legal-section {
  margin-top: 32rpx;
}
.legal-important {
  padding: 22rpx 24rpx;
  border-left: 5rpx solid #0f8f99;
  border-radius: 8rpx;
  background: #f0fdfa;
}
.legal-heading,
.legal-paragraph,
.legal-entry-title {
  display: block;
}
.legal-heading {
  color: #172033;
  font-size: 30rpx;
  font-weight: 800;
}
.legal-paragraph {
  margin-top: 10rpx;
  color: #39475b;
  font-size: 26rpx;
  line-height: 1.75;
  overflow-wrap: anywhere;
}
.legal-entry {
  margin-top: 16rpx;
  padding: 18rpx 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 12rpx;
}
.legal-entry-title {
  color: #172033;
  font-size: 26rpx;
  font-weight: 700;
}
.legal-link,
.legal-copy {
  display: inline-block;
  margin: 12rpx 0 0;
  padding: 0;
  background: transparent;
  color: #096a74;
  font-size: 24rpx;
  line-height: 1.7;
  text-decoration: underline;
}
.legal-copy::after {
  border: 0;
}
</style>
