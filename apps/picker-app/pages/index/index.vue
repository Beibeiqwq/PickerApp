<template>
  <view class="boot-page">
    <text class="boot-title">智捡管家</text>
    <text class="boot-subtitle">正在检查登录状态...</text>
  </view>
</template>

<script setup>
import { onMounted } from 'vue'
import { getToken } from '../../stores/session'
import { takePushTarget } from '../../utils/navigation'

onMounted(() => {
  if (getToken()) {
    uni.reLaunch({ url: takePushTarget() || '/pages/home/index' })
    return
  }

  uni.reLaunch({ url: '/pages/login/login' })
})
</script>

<style>
.boot-page {
  min-height: 100vh;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  background: #f6f8fb;
  color: #172033;
}

.boot-title {
  font-size: 46rpx;
  font-weight: 900;
}

.boot-subtitle {
  margin-top: 16rpx;
  color: #697586;
  font-size: 26rpx;
}
</style>
