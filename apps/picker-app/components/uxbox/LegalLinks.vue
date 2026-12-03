<template>
  <view class="legal-links">
    <navigator :url="getUxRoute('service_agreement')">《用户服务协议》</navigator>
    <navigator :url="getUxRoute('privacy_policy')">《隐私政策》</navigator>
  </view>
</template>

<script setup>
import { getUxRoute } from '../../data/uxbox'
</script>

<style scoped>
.legal-links {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 8rpx 12rpx;
  color: #096a74;
  font-size: 25rpx;
  font-weight: 700;
  line-height: 1.7;
  text-decoration: underline;
}
</style>
