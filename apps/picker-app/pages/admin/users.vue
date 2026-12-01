<template>
  <UxShell title="用户管理" active-tab="profile" show-back>
  <view class="ux-content">
    <view class="top-bar">
      <text class="title">用户列表</text>
      <button class="mini-button" @click="loadData">刷新</button>
    </view>

    <view class="ux-split-layout admin-users-layout">
      <view class="ux-split-panel">
        <view class="search-card">
          <input
            v-model="searchKeyword"
            class="input search-input"
            confirm-type="search"
            placeholder="查询账号、用户名称、手机号"
            @confirm="handleSearch"
          />
          <view class="search-actions">
            <button class="mini-button" @click="handleSearch">查询</button>
            <button class="ghost-button" @click="resetSearch">重置</button>
          </view>
        </view>

        <view class="form-card">
          <input v-model="form.username" class="input" placeholder="账号" />
          <input v-model="form.password" class="input" password placeholder="初始密码" />
          <input v-model="form.displayName" class="input" placeholder="显示名称" />
          <picker :range="roleLabels" :value="roleIndex" @change="onRoleChange">
            <view class="picker-field">角色：{{ roleLabels[roleIndex] }}</view>
          </picker>
          <button class="primary-button" :loading="saving" @click="handleCreate">新增用户</button>
        </view>
      </view>
      <view class="ux-split-panel">
        <view v-if="vehicles.length === 0" class="hint-card">
          还没有车辆，请先到车辆管理中新增车辆。
        </view>

        <view class="ux-grid-two">
          <view v-for="user in users" :key="user.id" class="list-card">
            <view class="user-head">
              <view>
                <text class="item-title">{{ user.display_name || user.username }}</text>
                <text class="item-sub">
                  {{ user.username }} · {{ user.role === 'admin' ? '管理员' : '普通用户' }} · 已绑定 {{ user.vehicle_count || 0 }} 辆
                </text>
              </view>
              <view class="user-actions">
                <text class="badge">{{ user.status }}</text>
                <button
                  class="danger-button"
                  :loading="deletingUserId === user.id"
                  @click="confirmDeleteUser(user)"
                >
                  移除账号
                </button>
              </view>
            </view>

            <view class="bind-panel">
              <text class="bind-title">可查看车辆</text>
              <text v-if="user.role === 'admin'" class="bind-note">管理员默认可查看全部车辆</text>

              <checkbox-group @change="onVehicleChange(user.id, $event)">
                <label v-for="vehicle in vehicles" :key="vehicle.id" class="vehicle-option">
                  <checkbox
                    :value="vehicle.id"
                    :checked="isVehicleChecked(user.id, vehicle.id)"
                    color="#1f6feb"
                  />
                  <view class="vehicle-option-body">
                    <text class="vehicle-name">{{ vehicle.name }}</text>
                    <text class="vehicle-sn">{{ vehicle.sn }}</text>
                    <view
                      v-if="isVehicleChecked(user.id, vehicle.id) && hasVehicleBindingInfo(user, vehicle.id)"
                      class="vehicle-billing-meta"
                    >
                      <text>绑定时间：{{ bindingTimeText(user, vehicle.id) }}</text>
                      <text>租赁截止：{{ leaseExpiresText(user, vehicle.id) }}</text>
                      <text>下次扣费：{{ nextBillingText(user, vehicle.id) }}</text>
                      <text v-if="nextBillingInsufficient(user, vehicle.id)" class="billing-warning">
                        余额不足，下次扣费需要 ¥{{ nextBillingAmountText(user, vehicle.id) }}
                      </text>
                    </view>
                  </view>
                </label>
              </checkbox-group>

              <button
                class="save-button"
                :loading="bindingUserId === user.id"
                @click="saveBinding(user)"
              >
                保存绑定
              </button>
              <view v-if="billingResultMap[user.id]" class="billing-result">
                {{ billingResultMap[user.id] }}
              </view>
            </view>

            <view class="bind-panel">
              <text class="bind-title">修改密码</text>
              <input
                v-model="passwordMap[user.id]"
                class="input"
                password
                placeholder="输入新密码"
              />
              <button
                class="save-button"
                :loading="passwordUserId === user.id"
                @click="savePassword(user)"
              >
                保存新密码
              </button>
            </view>

            <view class="bind-panel">
              <text class="bind-title">余额管理</text>
              <text class="bind-note">当前余额：¥{{ centsToYuan(user.balance_cents || 0) }}</text>
              <text v-if="hasOverdue(user)" class="overdue-note">
                当前欠费：¥{{ centsToYuan(user.overdue_cents || 0) }}，{{ user.overdue_count || 0 }} 笔
              </text>
              <input
                v-model="balanceMap[user.id]"
                class="input"
                type="digit"
                placeholder="输入余额（元）"
              />
              <button
                class="save-button"
                :loading="balanceUserId === user.id"
                @click="saveBalance(user)"
              >
                保存余额
              </button>
              <button
                v-if="hasOverdue(user)"
                class="danger-button clear-overdue-button"
                :loading="clearOverdueUserId === user.id"
                @click="confirmClearOverdue(user)"
              >
                清空欠费
              </button>
            </view>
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
import {
  bindUserVehicles,
  clearUserOverdue,
  createUser,
  deleteUser,
  fetchAdminUsers,
  fetchAdminVehicles,
  setUserBalance,
  updateUser
} from '../../services/adminApi'

const users = ref([])
const vehicles = ref([])
const selectedVehicleMap = reactive({})
const passwordMap = reactive({})
const balanceMap = reactive({})
const billingResultMap = reactive({})
const saving = ref(false)
const bindingUserId = ref('')
const passwordUserId = ref('')
const balanceUserId = ref('')
const clearOverdueUserId = ref('')
const deletingUserId = ref('')
const searchKeyword = ref('')
const roleLabels = ['普通用户', '管理员']
const roleValues = ['user', 'admin']
const roleIndex = ref(0)
const form = reactive({
  username: '',
  password: '',
  displayName: '',
  role: 'user'
})

onMounted(loadData)

async function loadData() {
  try {
    const [userRows, vehicleRows] = await Promise.all([
      fetchAdminUsers(searchKeyword.value),
      fetchAdminVehicles()
    ])
    users.value = userRows
    vehicles.value = vehicleRows
    resetSelectedVehicles(userRows)
  } catch (error) {
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  }
}

async function handleSearch() {
  await loadData()
}

async function resetSearch() {
  searchKeyword.value = ''
  await loadData()
}

function resetSelectedVehicles(userRows) {
  Object.keys(selectedVehicleMap).forEach((key) => {
    delete selectedVehicleMap[key]
  })
  userRows.forEach((user) => {
    selectedVehicleMap[user.id] = [...(user.vehicle_ids || [])]
    passwordMap[user.id] = ''
    balanceMap[user.id] = centsToYuan(user.balance_cents || 0)
  })
}

function onRoleChange(event) {
  roleIndex.value = Number(event.detail.value)
  form.role = roleValues[roleIndex.value]
}

function onVehicleChange(userId, event) {
  selectedVehicleMap[userId] = event.detail.value
}

function isVehicleChecked(userId, vehicleId) {
  return (selectedVehicleMap[userId] || []).includes(vehicleId)
}

function boundVehicleOf(user, vehicleId) {
  return (user.vehicles || []).find((vehicle) => vehicle.id === vehicleId)
}

function hasVehicleBindingInfo(user, vehicleId) {
  return Boolean(boundVehicleOf(user, vehicleId))
}

function bindingTimeText(user, vehicleId) {
  return formatTime(boundVehicleOf(user, vehicleId)?.bindingStartedAt)
}

function leaseExpiresText(user, vehicleId) {
  return formatDate(boundVehicleOf(user, vehicleId)?.leaseExpiresAt) || '长期租赁'
}

function nextBillingText(user, vehicleId) {
  const vehicle = boundVehicleOf(user, vehicleId)
  const time = formatTime(vehicle?.nextBillingAt)
  if (time === '-') return '-'
  return `${time} ¥${nextBillingAmountText(user, vehicleId)}`
}

function nextBillingAmountText(user, vehicleId) {
  return centsToYuan(boundVehicleOf(user, vehicleId)?.nextBillingAmountCents || 0)
}

function nextBillingInsufficient(user, vehicleId) {
  return Boolean(boundVehicleOf(user, vehicleId)?.nextBillingInsufficient)
}

async function handleCreate() {
  if (!form.username || !form.password) {
    uni.showToast({ title: '账号和密码必填', icon: 'none' })
    return
  }

  saving.value = true
  try {
    await createUser({ ...form })
    form.username = ''
    form.password = ''
    form.displayName = ''
    form.role = 'user'
    roleIndex.value = 0
    await loadData()
  } catch (error) {
    uni.showToast({ title: error.message || '新增失败', icon: 'none' })
  } finally {
    saving.value = false
  }
}

async function saveBinding(user) {
  bindingUserId.value = user.id
  try {
    const result = await bindUserVehicles(user.id, selectedVehicleMap[user.id] || [])
    billingResultMap[user.id] = billingResultText(result.billingResult)
    uni.showToast({ title: '绑定已保存', icon: 'success' })
    await loadData()
  } catch (error) {
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    bindingUserId.value = ''
  }
}

function billingResultText(result) {
  return `扣费结果：${result?.message || '本次没有新增扣费'}`
}

async function savePassword(user) {
  const password = passwordMap[user.id]
  if (!password) {
    uni.showToast({ title: '请输入新密码', icon: 'none' })
    return
  }

  passwordUserId.value = user.id
  try {
    await updateUser(user.id, { password })
    passwordMap[user.id] = ''
    uni.showToast({ title: '密码已修改', icon: 'success' })
  } catch (error) {
    uni.showToast({ title: error.message || '修改失败', icon: 'none' })
  } finally {
    passwordUserId.value = ''
  }
}

async function saveBalance(user) {
  const balanceCents = yuanToCents(balanceMap[user.id])
  if (balanceCents < 0) {
    uni.showToast({ title: '余额金额不合法', icon: 'none' })
    return
  }

  balanceUserId.value = user.id
  try {
    const result = await setUserBalance(user.id, balanceCents)
    billingResultMap[user.id] = billingResultText(result.billingResult)
    uni.showToast({ title: '余额已保存', icon: 'success' })
    await loadData()
  } catch (error) {
    uni.showToast({ title: error.message || '保存失败', icon: 'none' })
  } finally {
    balanceUserId.value = ''
  }
}

function hasOverdue(user) {
  return Number(user.overdue_count || 0) > 0 || Number(user.overdue_cents || 0) > 0
}

function confirmClearOverdue(user) {
  uni.showModal({
    title: '确认清空欠费',
    content: `将清空 ${user.username} 当前 ${user.overdue_count || 0} 笔欠费，不扣除余额。`,
    confirmText: '清空',
    confirmColor: '#d92d20',
    success: async (result) => {
      if (result.confirm) {
        await handleClearOverdue(user)
      }
    }
  })
}

async function handleClearOverdue(user) {
  clearOverdueUserId.value = user.id
  try {
    const result = await clearUserOverdue(user.id)
    billingResultMap[user.id] = result.clearResult?.message || '当前没有欠费'
    uni.showToast({ title: '欠费已清空', icon: 'success' })
    await loadData()
  } catch (error) {
    uni.showToast({ title: error.message || '清空失败', icon: 'none' })
  } finally {
    clearOverdueUserId.value = ''
  }
}

function confirmDeleteUser(user) {
  uni.showModal({
    title: '确认移除账号',
    content: `移除后账号 ${user.username} 将无法登录，并解除车辆绑定。`,
    confirmText: '移除',
    confirmColor: '#d92d20',
    success: async (result) => {
      if (result.confirm) {
        await removeUser(user)
      }
    }
  })
}

async function removeUser(user) {
  deletingUserId.value = user.id
  try {
    await deleteUser(user.id)
    uni.showToast({ title: '账号已移除', icon: 'success' })
    await loadData()
  } catch (error) {
    uni.showToast({ title: error.message || '移除失败', icon: 'none' })
  } finally {
    deletingUserId.value = ''
  }
}

function centsToYuan(value) {
  return (Number(value || 0) / 100).toFixed(2)
}

function yuanToCents(value) {
  const number = Number(value || 0)
  if (Number.isNaN(number)) return -1
  return Math.round(number * 100)
}

function formatTime(value) {
  if (!value) return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`
}

function formatDate(value) {
  if (!value) return ''
  const text = String(value)
  const match = text.match(/^(\d{4})-(\d{2})-(\d{2})/)
  if (match) return `${match[1]}-${match[2]}-${match[3]}`
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (num) => String(num).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`
}
</script>

<style>
.top-bar,
.user-head,
.user-actions,
.vehicle-option {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 16rpx;
}

.title {
  color: #172033;
  font-size: 32rpx;
  font-weight: 900;
}

.form-card,
.search-card,
.list-card,
.hint-card {
  margin-bottom: 22rpx;
  padding: 22rpx;
  border: 1rpx solid #e2e8f0;
  border-radius: 16rpx;
  background: #ffffff;
  box-shadow: 0 8rpx 24rpx rgba(15, 23, 42, 0.04);
  box-sizing: border-box;
}

.form-card {
  margin-top: 22rpx;
}

.search-card {
  margin-top: 22rpx;
}

.search-actions {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 16rpx;
}

.search-input {
  margin-bottom: 16rpx;
}

.hint-card {
  color: #697586;
  font-size: 26rpx;
}

.input,
.picker-field {
  height: 86rpx;
  margin-bottom: 16rpx;
  padding: 0 20rpx;
  border: 1rpx solid #d7dee8;
  border-radius: 16rpx;
  background: #f8fafc;
  color: #172033;
  line-height: 86rpx;
  font-size: 28rpx;
  box-sizing: border-box;
}

.primary-button,
.mini-button,
.ghost-button,
.save-button,
.danger-button {
  margin: 0;
  min-height: 64rpx;
  padding: 0 22rpx;
  border-radius: 16rpx;
  display: flex;
  align-items: center;
  justify-content: center;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
  color: #ffffff;
  font-size: 26rpx;
  line-height: 1;
  box-sizing: border-box;
}

.primary-button,
.save-button {
  width: 100%;
  min-height: 78rpx;
}

.save-button {
  margin-top: 18rpx;
  background: linear-gradient(135deg, #06b6d4, #14b8a6);
}

.danger-button {
  min-width: 148rpx;
  min-height: 64rpx;
  padding: 0 18rpx;
  background: #dc2626;
}

.ghost-button {
  border: 1rpx solid #cbd5e1;
  background: #ffffff;
  color: #172033;
}

.item-title {
  display: block;
  color: #172033;
  font-size: 30rpx;
  font-weight: 900;
}

.item-sub {
  display: block;
  margin-top: 6rpx;
  color: #697586;
  font-size: 24rpx;
}

.badge {
  flex-shrink: 0;
  padding: 8rpx 12rpx;
  border-radius: 16rpx;
  background: #f1f5f9;
  color: #475569;
  font-size: 22rpx;
}

.bind-panel {
  margin-top: 18rpx;
  padding-top: 18rpx;
  border-top: 1rpx solid #e2e8f0;
}

.bind-title {
  display: block;
  margin-bottom: 10rpx;
  font-size: 26rpx;
  font-weight: 800;
}

.bind-note {
  display: block;
  margin-bottom: 12rpx;
  color: #697586;
  font-size: 22rpx;
}

.overdue-note {
  display: block;
  margin-bottom: 12rpx;
  color: #b42318;
  font-size: 24rpx;
  font-weight: 800;
}

.clear-overdue-button {
  width: 100%;
  margin-top: 14rpx;
}

.billing-result {
  margin-top: 14rpx;
  padding: 12rpx 14rpx;
  border-radius: 16rpx;
  background: #ecfdf3;
  color: #167647;
  font-size: 24rpx;
  font-weight: 700;
}

.vehicle-option {
  align-items: flex-start;
  justify-content: flex-start;
  padding: 14rpx 0;
}

.vehicle-option-body {
  min-width: 0;
  flex: 1;
}

.vehicle-name {
  display: block;
  font-size: 26rpx;
  font-weight: 800;
}

.vehicle-sn {
  display: block;
  margin-top: 4rpx;
  color: #697586;
  font-size: 22rpx;
}

.vehicle-billing-meta {
  display: grid;
  gap: 6rpx;
  margin-top: 8rpx;
  color: #475569;
  font-size: 22rpx;
}

.billing-warning {
  color: #b42318;
  font-weight: 800;
}
</style>
