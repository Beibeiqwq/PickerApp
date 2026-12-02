<template>
  <UxShell title="鸡房管理" active-tab="henhouse" show-back>
    <view class="ux-content henhouse-list-content">
      <view class="total-card">
        <view>
          <text class="total-label">总鸡房数</text>
          <text class="total-value">{{ henhouses.length }}</text>
        </view>
        <view class="total-mark">
          <UxIcon name="house" :size="86" />
        </view>
      </view>

      <view v-if="loading" class="empty-card">正在加载后端数据...</view>
      <view v-else-if="henhouses.length === 0" class="empty-card">暂无鸡房数据</view>

      <view class="ux-grid-responsive">
        <view
          v-for="item in henhouses"
          :key="item.id"
          class="ux-list-card ux-row"
          @click="goDetail(item)"
        >
          <image class="ux-list-image" :src="henhouseImage(item)" mode="aspectFill" />
          <view class="ux-list-body">
            <text class="ux-card-title">{{ item.name }}</text>
            <text class="ux-card-desc">{{ item.location || '未填写位置' }}</text>
            <view class="henhouse-foot">
              <text class="robot-count">{{ item.robotCount || 0 }} 台小车</text>
              <UxIcon class="quick-arrow" name="chevron-right" :size="34" />
            </view>
          </view>
        </view>
      </view>

      <button class="ux-action-button icon-button ux-content-action" @click="goAdd">
        <UxIcon name="plus" :size="32" />
        <text>添加鸡房</text>
      </button>
    </view>
  </UxShell>
</template>

<script setup>
import { onMounted, ref } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import { getUxRoute, getUxWarehouseImage } from '../../data/uxbox'
import { fetchHenhouses } from '../../services/businessApi'

const henhouses = ref([])
const loading = ref(false)
let loaded = false

onMounted(loadHenhouses)
onShow(() => {
  if (loaded) loadHenhouses()
})

async function loadHenhouses() {
  loading.value = true
  try {
    const data = await fetchHenhouses()
    henhouses.value = data.items || []
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loaded = true
    loading.value = false
  }
}

function goDetail(item) {
  uni.navigateTo({ url: `${getUxRoute('henhouse_details')}?id=${item.id}` })
}

function goAdd() {
  uni.navigateTo({ url: getUxRoute('add_henhouse') })
}

function henhouseImage(item) {
  return getUxWarehouseImage(item)
}
</script>

<style scoped>
.total-card {
  margin-bottom: 22rpx;
  padding: 28rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
  border-radius: 16rpx;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
}

.total-label {
  display: block;
  font-size: 24rpx;
  opacity: 0.9;
}

.total-value {
  display: block;
  margin-top: 8rpx;
  font-size: 56rpx;
  font-weight: 900;
}

.total-mark {
  width: 116rpx;
  height: 116rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  opacity: 0.45;
}

.henhouse-image {
  width: 168rpx;
  height: 168rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  background: #ecfeff;
  color: #0f8f99;
}

.icon-button {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 12rpx;
}

.henhouse-foot {
  margin-top: 22rpx;
  display: flex;
  align-items: center;
  justify-content: space-between;
}

.robot-count {
  color: #0f8f99;
  font-size: 25rpx;
  font-weight: 800;
}

.quick-arrow {
  color: #98a2b3;
}

.empty-card {
  margin-bottom: 22rpx;
  padding: 28rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  color: #697586;
  font-size: 26rpx;
}

@media (min-width: 768px) {
  .henhouse-list-content .ux-grid-responsive .ux-list-card {
    flex-direction: column;
    align-items: stretch;
  }

  .henhouse-list-content .ux-list-body {
    display: flex;
    flex-direction: column;
  }

  .henhouse-list-content .ux-list-image {
    width: 100%;
    height: 144px;
  }

  .henhouse-list-content .henhouse-foot {
    margin-top: auto;
    padding-top: 18rpx;
  }
}
</style>
