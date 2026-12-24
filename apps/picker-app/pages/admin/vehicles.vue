<template>
  <UxShell title="车辆管理" active-tab="henhouse" show-back>
    <view class="ux-content fleet">
      <view class="fleet-summary">
        <button
          v-for="metric in metrics"
          :key="metric.id"
          class="fleet-metric"
          :class="[metric.id, { selected: activeFilter === metric.id }]"
          :aria-pressed="activeFilter === metric.id"
          @click="activeFilter = metric.id"
        >
          <text class="fleet-metric-label">{{ metric.label }}</text>
          <text class="fleet-metric-value">{{ loaded ? stats[metric.id] : '—' }}</text>
        </button>
      </view>

      <view class="fleet-panel">
        <view class="fleet-toolbar">
          <view class="fleet-search">
            <UxIcon name="search" :size="26" />
            <input v-model="keyword" placeholder="搜索名称、SN、车辆 ID 或备注" aria-label="搜索车辆" />
            <button v-if="keyword" class="fleet-clear" aria-label="清除搜索" @click="keyword = ''">清除</button>
          </view>
          <view class="fleet-actions">
            <button class="fleet-button" :disabled="loading" @click="loadVehicles">刷新</button>
            <button class="fleet-button" @click="goAssignVehicle">分配车辆</button>
            <button class="fleet-button primary" :aria-expanded="showCreate" @click="showCreate = !showCreate">
              {{ showCreate ? '收起表单' : '新增车辆' }}
            </button>
          </view>
        </view>

        <view v-if="showCreate" class="fleet-form">
          <text class="fleet-form-title">新增车辆</text>
          <view class="fleet-form-fields">
            <input v-model="form.name" class="fleet-input" placeholder="车辆名称 *" aria-label="车辆名称" />
            <input v-model="form.sn" class="fleet-input" placeholder="车辆 SN *" aria-label="车辆 SN" />
            <input v-model="form.remark" class="fleet-input" placeholder="备注（可选）" aria-label="车辆备注" />
          </view>
          <button class="fleet-button primary" :loading="saving" :disabled="saving" @click="handleCreate">创建车辆</button>
        </view>

        <view v-if="loadFailed" class="fleet-state error" role="alert">车辆加载失败，请刷新重试</view>
        <view v-else-if="!loaded" class="fleet-state">正在加载车辆…</view>
        <view v-else-if="!visibleVehicles.length" class="fleet-state">
          {{ vehicles.length ? '没有符合条件的车辆' : '暂无车辆' }}
        </view>

        <view v-if="visibleVehicles.length" class="fleet-scroll">
          <view class="fleet-table" :class="{ 'is-table': wideWeb }" :role="wideWeb ? 'table' : undefined" aria-label="车辆列表">
            <view v-if="wideWeb" class="fleet-row fleet-head" role="row">
              <text role="columnheader">车辆</text>
              <text role="columnheader">状态</text>
              <text role="columnheader">电量 / 捡蛋</text>
              <text role="columnheader">最近上报</text>
              <text role="columnheader">押金 / 扣费</text>
              <text class="fleet-end" role="columnheader">操作</text>
            </view>
            <view v-for="vehicle in visibleVehicles" :key="vehicle.id" class="fleet-row fleet-record" :role="wideWeb ? 'row' : undefined">
              <view class="fleet-identity" :role="wideWeb ? 'cell' : undefined">
                <text class="fleet-name">{{ vehicle.name || '未命名车辆' }}</text>
                <text v-if="vehicle.sn" class="fleet-caption">SN：{{ vehicle.sn }}</text>
                <VehicleId :vehicle-id="vehicle.id" />
                <text v-if="vehicle.remark && vehicle.remark !== vehicle.name" class="fleet-caption">{{ vehicle.remark }}</text>
              </view>
              <view class="fleet-status" :role="wideWeb ? 'cell' : undefined">
                <text class="fleet-badge" :class="statusTone(vehicle)">{{ statusText(vehicle) }}</text>
              </view>
              <view :role="wideWeb ? 'cell' : undefined">
                <text v-if="!wideWeb" class="fleet-label">电量 / 捡蛋</text>
                <text>{{ formatPercent(vehicle.batteryPercent) }}</text>
                <text v-if="typeof vehicle.collectedEggsToday === 'number'" class="fleet-caption">{{ vehicle.collectedEggsToday }} 个</text>
              </view>
              <view class="fleet-time" :role="wideWeb ? 'cell' : undefined">
                <text v-if="!wideWeb" class="fleet-label">最近上报</text>
                <text>{{ adminTime(vehicle.updated_at || vehicle.last_online_at) }}</text>
              </view>
              <view class="fleet-billing" :role="wideWeb ? 'cell' : undefined">
                <text v-if="!wideWeb" class="fleet-label">押金 / 扣费</text>
                <text>{{ depositLabels[vehicle.deposit_status] || '未配置' }}</text>
                <text class="fleet-caption">{{ billingEnabled(vehicle) ? '自动扣费已启用' : '自动扣费已停用' }}</text>
              </view>
              <view class="fleet-actions fleet-row-actions" :role="wideWeb ? 'cell' : undefined">
                <button v-if="vehicle.status !== 'disabled'" class="fleet-button" @click="openStatus(vehicle)">查看状态</button>
                <button class="fleet-button" @click="editVehicle(vehicle)">编辑设置</button>
              </view>
            </view>
          </view>
        </view>

        <view v-if="loaded" class="fleet-footer">
          <text>共 {{ visibleVehicles.length }} 台车辆</text>
          <text v-if="averageBattery !== null">在线车辆平均电量 {{ formatPercent(averageBattery) }}</text>
        </view>
      </view>
    </view>
  </UxShell>
</template>

<script setup>
import { computed, ref } from 'vue'
import { onHide, onShow, onUnload } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import VehicleId from '../../components/uxbox/VehicleId.vue'
import { getUxRoute } from '../../data/uxbox'
import { createVehicle, fetchAdminVehicles } from '../../services/adminApi'
import { useViewport } from '../../stores/viewport'
import { adminTime } from '../../utils/adminDisplay'
import { adminVehicleStats, isAdminVehicleAbnormal } from '../../utils/adminVehicle'
import { formatPercent } from '../../utils/status'

const metrics = [
  { id: 'total', label: '全部车辆' },
  { id: 'online', label: '在线' },
  { id: 'offline', label: '离线' },
  { id: 'abnormal', label: '异常' }
]
const depositLabels = { paid: '已缴', unpaid: '未缴', refunded: '已退', waived: '无需押金' }
const vehicles = ref([])
const loading = ref(false)
const loaded = ref(false)
const loadFailed = ref(false)
const saving = ref(false)
const showCreate = ref(false)
const keyword = ref('')
const activeFilter = ref('total')
const form = ref({ name: '', sn: '', remark: '' })
const { viewport, isSplitView } = useViewport()
const wideWeb = computed(() => viewport.isH5 && isSplitView.value)
const stats = computed(() => adminVehicleStats(vehicles.value))
const averageBattery = computed(() => {
  const values = vehicles.value.filter((vehicle) => vehicle.online).map((vehicle) => vehicle.batteryPercent)
    .filter(Number.isFinite)
  return values.length ? values.reduce((total, value) => total + value, 0) / values.length : null
})
const visibleVehicles = computed(() => {
  const query = keyword.value.trim().toLowerCase()
  return vehicles.value.filter((vehicle) => {
    if (activeFilter.value === 'online' && !vehicle.online) return false
    if (activeFilter.value === 'offline' && vehicle.online) return false
    if (activeFilter.value === 'abnormal' && !isAdminVehicleAbnormal(vehicle)) return false
    return !query || [vehicle.name, vehicle.sn, vehicle.id, vehicle.remark]
      .some((value) => String(value ?? '').toLowerCase().includes(query))
  })
})

let refreshTimer
let pendingLoad

onShow(() => {
  loadVehicles()
  refreshTimer = setInterval(loadVehicles, 10_000)
})
onHide(stopRefresh)
onUnload(stopRefresh)

function stopRefresh() {
  clearInterval(refreshTimer)
}

function loadVehicles() {
  if (pendingLoad) return pendingLoad
  loading.value = true
  pendingLoad = fetchAdminVehicles().then((rows) => {
    vehicles.value = rows
    loaded.value = true
    loadFailed.value = false
  }).catch(() => {
    loadFailed.value = true
  }).finally(() => {
    loading.value = false
    pendingLoad = null
  })
  return pendingLoad
}

async function handleCreate() {
  if (saving.value) return
  const payload = {
    name: form.value.name.trim(),
    sn: form.value.sn.trim(),
    remark: form.value.remark.trim()
  }
  if (!payload.name || !payload.sn) {
    uni.showToast({ title: '车辆名称和 SN 必填', icon: 'none' })
    return
  }
  saving.value = true
  try {
    await createVehicle(payload)
    form.value = { name: '', sn: '', remark: '' }
    showCreate.value = false
    keyword.value = ''
    activeFilter.value = 'total'
    await pendingLoad
    await loadVehicles()
    uni.showToast({ title: '车辆已创建', icon: 'success' })
  } catch (error) {
    uni.showToast({ title: error.message || '创建失败', icon: 'none' })
  } finally {
    saving.value = false
  }
}

function openStatus(vehicle) {
  const id = encodeURIComponent(vehicle.id)
  const name = encodeURIComponent(vehicle.name || vehicle.sn || vehicle.id)
  uni.navigateTo({ url: getUxRoute('picker_robot_details') + '?vehicleId=' + id + '&name=' + name })
}

function editVehicle(vehicle) {
  uni.navigateTo({ url: getUxRoute('admin_vehicle_detail') + '?id=' + encodeURIComponent(vehicle.id) })
}

function goAssignVehicle() {
  uni.navigateTo({ url: getUxRoute('admin_users') })
}

function statusText(vehicle) {
  if (vehicle.status === 'disabled') return '已禁用'
  if (!vehicle.online) return '离线'
  if (vehicle.overallLevel === 'ERROR') return '故障'
  if (vehicle.overallLevel === 'WARN') return '告警'
  return '在线'
}

function statusTone(vehicle) {
  if (!vehicle.online) return 'offline'
  if (vehicle.overallLevel === 'ERROR') return 'error'
  if (vehicle.overallLevel === 'WARN') return 'warning'
  return 'online'
}

function billingEnabled(vehicle) {
  return vehicle.billing_enabled == null || Number(vehicle.billing_enabled) === 1
}
</script>

<style scoped>
.fleet {
  display: grid;
  gap: 24px;
  min-width: 0;
  padding-block: 24px 36px;
}

.fleet-summary {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 16px;
}

.fleet-metric {
  display: grid;
  gap: 8px;
  width: 100%;
  margin: 0;
  padding: 16px 20px;
  border: 1px solid #e2e8f0;
  border-radius: 14px;
  background: #fff;
  text-align: left;
  line-height: 1.3;
}

.fleet-metric.selected {
  border-color: #479aa3;
  background: #f1faf9;
}

.fleet-metric::after,
.fleet-button::after,
.fleet-clear::after {
  border: 0;
}

.fleet-metric-label,
.fleet-label {
  color: #536377;
  font-size: 13px;
}

.fleet-metric-value {
  color: #172033;
  font-size: 26px;
  font-weight: 750;
  font-variant-numeric: tabular-nums;
}

.fleet-metric.online .fleet-metric-value { color: #087a67; }
.fleet-metric.abnormal .fleet-metric-value { color: #975d13; }

.fleet-panel {
  min-width: 0;
  overflow: hidden;
  border: 1px solid #e2e8f0;
  border-radius: 16px;
  background: #fff;
  box-shadow: 0 8px 24px rgb(15 23 42 / 4%);
}

.fleet-toolbar,
.fleet-search,
.fleet-actions,
.fleet-footer {
  display: flex;
  align-items: center;
  gap: 8px;
}

.fleet-toolbar,
.fleet-footer {
  flex-wrap: wrap;
  justify-content: space-between;
  padding: 18px 20px;
}

.fleet-toolbar {
  gap: 16px;
}

.fleet-search {
  flex: 0 1 360px;
  min-width: 200px;
  min-height: 42px;
  padding: 0 10px;
  border: 1px solid #ccd7e3;
  border-radius: 8px;
  box-sizing: border-box;
  color: #52647a;
}

.fleet-search input {
  flex: 1;
  min-width: 0;
  color: #172033;
  font-size: 13px;
}

.fleet-clear {
  flex-shrink: 0;
  margin: 0;
  padding: 0 3px;
  background: transparent;
  color: #096a74;
  font-size: 12px;
  line-height: 32px;
}

.fleet-actions {
  flex-wrap: wrap;
}

.fleet-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-height: 42px;
  margin: 0;
  padding: 0 12px;
  border: 1px solid #d1dde7;
  border-radius: 8px;
  background: #fff;
  color: #285468;
  font-size: 13px;
  font-weight: 600;
  line-height: 1.2;
  white-space: nowrap;
}

.fleet-button.primary {
  border-color: #096a74;
  background: #096a74;
  color: #fff;
}

.fleet-button[disabled] {
  opacity: .55;
}

.fleet-form {
  display: grid;
  justify-items: start;
  gap: 12px;
  margin: 0 20px 20px;
  padding: 16px;
  border: 1px solid #e2e8f0;
  border-radius: 8px;
  background: #f8fafc;
}

.fleet-form-title,
.fleet-name {
  display: block;
  color: #172033;
  font-weight: 700;
}

.fleet-form-fields {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 10px;
  width: 100%;
}

.fleet-input {
  min-height: 36px;
  padding: 0 10px;
  border: 1px solid #ccd7e3;
  border-radius: 8px;
  background: #fff;
  color: #172033;
  font-size: 13px;
}

.fleet-scroll {
  overflow-x: auto;
}

.fleet-table {
  color: #34445a;
  font-size: 13px;
}

.fleet-table.is-table {
  min-width: 720px;
}

.fleet-row {
  display: grid;
  gap: 10px;
  box-sizing: border-box;
}

.is-table .fleet-row {
  grid-template-columns: minmax(138px, 1.5fr) minmax(66px, .7fr) minmax(64px, .75fr)
    minmax(126px, 1.15fr) minmax(90px, .95fr) minmax(134px, 1.05fr);
  align-items: center;
  gap: 12px;
  padding: 16px 20px;
}

/* #ifdef MP-WEIXIN */
.fleet-row > view
/* #endif */
/* #ifndef MP-WEIXIN */
.fleet-row > *
/* #endif */
{
  min-width: 0;
  overflow-wrap: anywhere;
}

.fleet-head {
  min-height: 48px;
  border-top: 1px solid #e2e8f0;
  background: #f5f8fb;
  color: #536377;
  font-size: 12px;
  font-weight: 700;
}

.fleet-record {
  min-height: 80px;
}

.fleet-record + .fleet-record {
  border-top: 1px solid #edf1f5;
}

.is-table .fleet-record:hover {
  background: #f8fafc;
}

.fleet-caption,
.fleet-label {
  display: block;
  margin-top: 3px;
  color: #64748b;
  font-size: 12px;
  line-height: 1.4;
}

.fleet-time,
.fleet-footer {
  color: #536377;
  font-variant-numeric: tabular-nums;
}

.fleet-badge {
  display: inline-block;
  padding: 4px 8px;
  border-radius: 999px;
  background: #edf2f7;
  color: #536377;
  font-size: 12px;
  line-height: 1.25;
  white-space: nowrap;
}

.fleet-badge.online { background: #e8f5ef; color: #087a67; }
.fleet-badge.warning { background: #fef4df; color: #815815; }
.fleet-badge.error { background: #fceae8; color: #b42318; }

.fleet-end {
  text-align: right;
}

.is-table .fleet-row-actions {
  justify-content: flex-end;
  flex-wrap: nowrap;
}

.fleet-row-actions .fleet-button {
  min-height: 32px;
  padding: 0 7px;
  font-size: 12px;
}

.fleet-table:not(.is-table) {
  display: grid;
  gap: 14px;
  padding: 0 16px 16px;
}

.fleet-table:not(.is-table) .fleet-record {
  grid-template-columns: repeat(2, minmax(0, 1fr));
  align-items: start;
  gap: 14px 12px;
  padding: 16px;
  border: 1px solid #e6edf3;
  border-radius: 12px;
  background: #fcfdff;
}

.fleet-table:not(.is-table) .fleet-identity {
  grid-area: 1 / 1 / 2 / -1;
  padding-right: 60px;
}

.fleet-table:not(.is-table) .fleet-status {
  grid-area: 1 / 2 / 2 / -1;
  justify-self: end;
}

.fleet-table:not(.is-table) .fleet-row-actions {
  display: grid;
  grid-column: 1 / -1;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  align-self: end;
  padding-top: 14px;
  border-top: 1px solid #edf1f5;
}

.fleet-table:not(.is-table) .fleet-row-actions .fleet-button {
  width: 100%;
  min-height: 40px;
}

.fleet-table:not(.is-table) .fleet-row-actions .fleet-button:only-child {
  grid-column: 1 / -1;
}

@media (min-width: 768px) {
  .fleet-table:not(.is-table) {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }
}

.fleet-footer,
.fleet-state {
  border-top: 1px solid #edf1f5;
  font-size: 13px;
}

.fleet-state {
  padding: 26px 16px;
  color: #64748b;
  text-align: center;
}

.fleet-state.error {
  color: #b42318;
}

@media (min-width: 390px) and (max-width: 767px) {
  .fleet-table:not(.is-table) .fleet-record {
    grid-template-columns: repeat(3, minmax(0, 1fr));
  }
}

@media (max-width: 599px) {
  .fleet {
    gap: 18px;
    padding: 20px 16px 28px;
  }

  .fleet-summary {
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: 10px;
  }

  .fleet-metric {
    gap: 4px;
    padding: 12px 14px;
  }

  .fleet-toolbar,
  .fleet-footer {
    padding-inline: 16px;
  }

  .fleet-search {
    flex-basis: 100%;
  }

  .fleet-toolbar .fleet-actions {
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    width: 100%;
  }

  .fleet-form {
    margin-inline: 16px;
  }

  .fleet-form-fields {
    grid-template-columns: minmax(0, 1fr);
  }
}
</style>
