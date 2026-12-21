<template>
  <view class="user-panel-layer" @keydown.esc="close">
    <view class="user-panel-backdrop" @click="close"></view>
    <view class="user-panel" role="dialog" aria-modal="true" :aria-label="title">
      <view class="user-panel-heading">
        <text class="user-panel-title">{{ title }}</text>
        <button class="user-panel-close" aria-label="关闭用户面板" :disabled="Boolean(action)" @click="close">
          <UxIcon name="close" :size="36" />
        </button>
      </view>

      <scroll-view scroll-y class="user-panel-scroll">
        <view class="user-panel-body">
          <template v-if="mode === 'create'">
            <text class="user-panel-label">账号</text>
            <input v-model="form.username" class="user-panel-input" placeholder="输入账号" @blur="form.username = $event.detail.value" />
            <text class="user-panel-label">初始密码</text>
            <input v-model="form.password" class="user-panel-input" password placeholder="输入初始密码" @blur="form.password = $event.detail.value" />
            <text class="user-panel-label">显示名称</text>
            <input v-model="form.displayName" class="user-panel-input" placeholder="输入显示名称" @blur="form.displayName = $event.detail.value" />
            <text class="user-panel-label">角色</text>
            <picker :range="roleLabels" :value="roleIndex" @change="roleIndex = Number($event.detail.value)">
              <view class="user-panel-input user-panel-picker">{{ roleLabels[roleIndex] }}</view>
            </picker>
            <button class="user-panel-primary" :loading="action === 'create'" :disabled="busy" @click="submitCreate">
              新增用户
            </button>
          </template>

          <template v-else>
            <view class="user-panel-meta">
              <text>账号 {{ user.username }}</text>
              <text>角色 {{ adminRole(user.role) }}</text>
              <text>手机号 {{ user.phone_masked || '—' }}</text>
              <text>创建时间 {{ adminTime(user.created_at) }}</text>
              <text>账户余额 ¥{{ adminMoney(user.balance_cents) }}</text>
              <text>累计充值 ¥{{ adminMoney(user.total_recharge_cents) }}</text>
              <text v-if="hasOverdue" class="user-panel-warning">
                欠费 ¥{{ adminMoney(user.overdue_cents) }}（{{ user.overdue_count || 0 }} 笔）
              </text>
            </view>

            <view class="user-panel-section">
              <text class="user-panel-section-title">车辆绑定</text>
              <text v-if="user.role === 'admin'" class="user-panel-note">管理员默认可查看全部车辆。</text>
              <template v-else-if="mode === 'view'">
                <text v-if="!user.vehicles?.length" class="user-panel-note">暂无绑定车辆</text>
                <view v-for="vehicle in user.vehicles" :key="vehicle.id" class="user-panel-vehicle">
                  <text class="user-panel-vehicle-name">{{ vehicle.name }} · {{ vehicle.sn }}</text>
                  <view class="user-panel-billing">
                    <text>状态 {{ vehicle.online ? '在线' : '离线' }}</text>
                    <text>绑定时间 {{ adminTime(vehicle.bindingStartedAt) }}</text>
                    <text>租赁截止 {{ leaseDate(vehicle) || '长期租赁' }}</text>
                    <text>下次扣费 {{ nextBillingText(vehicle) }}</text>
                    <text v-if="vehicle.nextBillingInsufficient" class="user-panel-warning">余额不足</text>
                  </view>
                </view>
              </template>
              <template v-else>
                <text class="user-panel-note">输入车辆绑定码后添加车辆。车辆详情页可发放或重新生成绑定码。</text>
                <view class="user-panel-binding-form">
                  <input v-model="bindingCode" class="user-panel-input" placeholder="输入 24 位车辆绑定码" maxlength="24" />
                  <button class="user-panel-secondary" :loading="action === 'binding'" :disabled="busy" @click="saveBinding">按绑定码添加</button>
                </view>
                <text v-if="!user.vehicles?.length" class="user-panel-note">暂无绑定车辆</text>
                <view v-for="vehicle in user.vehicles" :key="vehicle.id" class="user-panel-vehicle">
                  <text class="user-panel-vehicle-name">{{ vehicle.name }} · {{ vehicle.sn }}</text>
                  <text class="user-panel-note">绑定码：{{ vehicle.bindingCode || '未发放' }}</text>
                  <button class="user-panel-secondary user-panel-warning" :loading="action === `unbind-${vehicle.id}`" :disabled="busy" @click="removeBinding(vehicle)">解除绑定</button>
                </view>
              </template>
            </view>

            <template v-if="mode === 'edit'">
              <view v-if="user.role !== 'admin' && user.vehicles?.length" class="user-panel-section">
                <text class="user-panel-section-title">车辆租期</text>
                <view v-for="vehicle in user.vehicles" :key="vehicle.id" class="user-panel-vehicle">
                  <text class="user-panel-vehicle-name">{{ vehicle.name }} · {{ vehicle.sn }}</text>
                  <view class="user-panel-actions">
                    <picker
                      mode="date"
                      :value="leaseDate(vehicle)"
                      :disabled="busy"
                      @change="saveLease(vehicle, $event.detail.value)"
                    >
                      <view class="user-panel-secondary">{{ leaseDate(vehicle) || '长期租赁 · 设置截止日期' }}</view>
                    </picker>
                    <button v-if="leaseDate(vehicle)" class="user-panel-secondary" :disabled="busy" @click="saveLease(vehicle, null)">
                      设为长期
                    </button>
                  </view>
                </view>
              </view>
              <text v-if="operationResult" class="user-panel-result">{{ operationResult }}</text>
              <view class="user-panel-section">
                <text class="user-panel-section-title">修改密码</text>
                <input v-model="password" class="user-panel-input" password placeholder="输入新密码" @blur="password = $event.detail.value" />
                <button class="user-panel-secondary" :loading="action === 'password'" :disabled="busy" @click="savePassword">保存新密码</button>
              </view>
              <view class="user-panel-section">
                <text class="user-panel-section-title">余额管理</text>
                <input v-model="balanceAmount" class="user-panel-input" type="digit" placeholder="输入充值或扣费金额（元）" @blur="balanceAmount = $event.detail.value" />
                <view class="user-panel-actions">
                  <button class="user-panel-secondary" :loading="action === 'recharge'" :disabled="busy" @click="changeBalance('recharge')">充值</button>
                  <button class="user-panel-secondary user-panel-warning" :loading="action === 'deduct'" :disabled="busy" @click="changeBalance('deduct')">扣费</button>
                  <button class="user-panel-secondary" :loading="action === 'balance'" :disabled="busy" @click="saveBalance">设置余额</button>
                  <button v-if="hasOverdue" class="user-panel-secondary user-panel-warning" :loading="action === 'overdue'" :disabled="busy" @click="confirmClearOverdue">清空欠费</button>
                </view>
              </view>
            </template>
          </template>
        </view>
      </scroll-view>
    </view>
  </view>
</template>

<script setup>
import { computed, reactive, ref, watch } from 'vue'
import {
  bindUserVehicleByCode,
  clearUserOverdue,
  createUser,
  deductUserBalance,
  rechargeUserBalance,
  setAdminUserVehicleLease,
  setUserBalance,
  unbindUserVehicle,
  updateUser
} from '../../services/adminApi'
import { adminMoney, adminRole, adminTime, adminUserName } from '../../utils/adminDisplay'
import UxIcon from './UxIcon.vue'

const props = defineProps({
  mode: { type: String, required: true },
  user: { type: Object, default: null },
  refreshing: Boolean
})
const emit = defineEmits(['close', 'created', 'changed'])

const roleValues = ['user', 'admin']
const roleLabels = roleValues.map(adminRole)
const roleIndex = ref(0)
const form = reactive({ username: '', password: '', displayName: '' })
const password = ref('')
const balance = ref('')
const balanceAmount = ref('')
const bindingCode = ref('')
const action = ref('')
const operationResult = ref('')
const busy = computed(() => Boolean(action.value) || props.refreshing)
const hasOverdue = computed(() => Number(props.user?.overdue_count) > 0 || Number(props.user?.overdue_cents) > 0)
const title = computed(() => props.mode === 'create'
  ? '新增用户'
  : `${props.mode === 'view' ? '查看' : '编辑'} · ${adminUserName(props.user)}`
)

watch(() => props.user?.balance_cents, (cents) => {
  balance.value = (Number(cents || 0) / 100).toFixed(2)
}, { immediate: true })

function close() {
  if (!action.value) emit('close')
}

async function runAction(name, request, successText, failureText) {
  action.value = name
  try {
    const result = await request()
    uni.showToast({ title: successText, icon: 'success' })
    return result
  } catch (error) {
    uni.showToast({ title: error.message || failureText, icon: 'none' })
    return null
  } finally {
    action.value = ''
  }
}

async function submitCreate() {
  if (!form.username || !form.password) {
    uni.showToast({ title: '账号和密码必填', icon: 'none' })
    return
  }
  const result = await runAction('create', () => createUser({
    ...form,
    role: roleValues[roleIndex.value]
  }), '用户已新增', '新增失败')
  if (result) emit('created')
}

async function saveBinding() {
  const code = bindingCode.value.trim().toLowerCase()
  if (!/^[0-9a-f]{24}$/.test(code)) {
    uni.showToast({ title: '请输入有效的 24 位绑定码', icon: 'none' })
    return
  }
  const result = await runAction(
    'binding', () => bindUserVehicleByCode(props.user.id, code), '车辆已绑定', '绑定失败'
  )
  if (result) {
    bindingCode.value = ''
    showBillingResult(result)
    emit('changed')
  }
}

async function removeBinding(vehicle) {
  const confirmed = await new Promise((resolve) => uni.showModal({
    title: '解除车辆绑定',
    content: `确定解除 ${vehicle.name || vehicle.sn} 的绑定吗？`,
    confirmText: '解除',
    confirmColor: '#b42318',
    success: ({ confirm }) => resolve(confirm)
  }))
  if (!confirmed) return
  const result = await runAction(
    `unbind-${vehicle.id}`, () => unbindUserVehicle(props.user.id, vehicle.id), '已解除绑定', '解除失败'
  )
  if (result) {
    showBillingResult(result)
    emit('changed')
  }
}

function leaseDate(vehicle) {
  return vehicle.leaseExpiresAt ? String(vehicle.leaseExpiresAt).slice(0, 10) : ''
}

async function saveLease(vehicle, leaseExpiresAt) {
  if (busy.value) return
  const result = await runAction(
    'lease', () => setAdminUserVehicleLease(props.user.id, vehicle.id, leaseExpiresAt), '租期已更新', '租期更新失败'
  )
  if (result) showBillingResult(result)
}

async function savePassword() {
  if (!password.value) {
    uni.showToast({ title: '请输入新密码', icon: 'none' })
    return
  }
  const result = await runAction(
    'password', () => updateUser(props.user.id, { password: password.value }), '密码已修改', '修改失败'
  )
  if (result) {
    password.value = ''
    showBillingResult(result)
  }
}

async function saveBalance() {
  const cents = Math.round(Number(balance.value) * 100)
  if (!balance.value.trim() || !Number.isSafeInteger(cents) || cents < 0) {
    uni.showToast({ title: '余额金额不合法', icon: 'none' })
    return
  }
  const result = await runAction(
    'balance', () => setUserBalance(props.user.id, cents), '余额已保存', '保存失败'
  )
  if (result) showBillingResult(result)
}

async function changeBalance(direction) {
  const cents = Math.round(Number(balanceAmount.value) * 100)
  if (!balanceAmount.value.trim() || !Number.isSafeInteger(cents) || cents <= 0) {
    uni.showToast({ title: '请输入大于 0 的金额', icon: 'none' })
    return
  }
  const request = direction === 'recharge' ? rechargeUserBalance : deductUserBalance
  const result = await runAction(direction, () => request(props.user.id, cents), direction === 'recharge' ? '充值成功' : '扣费成功', '操作失败')
  if (result) {
    balanceAmount.value = ''
    if (direction === 'deduct') showBillingResult(result)
    emit('changed')
  }
}

function confirmClearOverdue() {
  uni.showModal({
    title: '确认清空欠费',
    content: `将清空 ${props.user.username} 当前 ${props.user.overdue_count || 0} 笔欠费，不扣除余额。`,
    confirmText: '清空',
    confirmColor: '#b42318',
    success: async ({ confirm }) => {
      if (!confirm) return
      const result = await runAction(
        'overdue', () => clearUserOverdue(props.user.id), '欠费已清空', '清空失败'
      )
      if (result) {
        operationResult.value = result.clearResult?.message || '当前没有欠费'
        emit('changed')
      }
    }
  })
}

function showBillingResult(result) {
  operationResult.value = result.billingResult?.message || '本次没有新增扣费'
  emit('changed')
}

function nextBillingText(vehicle) {
  return vehicle.nextBillingAt
    ? `${adminTime(vehicle.nextBillingAt)} · ¥${adminMoney(vehicle.nextBillingAmountCents)}`
    : '—'
}
</script>

<style scoped>
.user-panel-layer,
.user-panel-backdrop {
  position: fixed;
  inset: 0;
}

.user-panel-layer {
  display: flex;
  justify-content: flex-end;
  z-index: 70;
}

.user-panel-backdrop {
  background: rgba(15, 23, 42, 0.44);
}

.user-panel {
  position: relative;
  display: flex;
  flex-direction: column;
  width: 460px;
  max-width: 100%;
  height: 100%;
  padding: var(--ux-safe-top, 0px) var(--ux-safe-right, 0px) var(--ux-safe-bottom, 0px) var(--ux-safe-left, 0px);
  box-sizing: border-box;
  background: #fff;
}

/* #ifdef MP-WEIXIN */
.user-panel {
  padding-top: var(--ux-header-height, 44px);
}
/* #endif */

.user-panel-heading,
.user-panel-actions,
.user-panel-binding-form,
.user-panel-option,
.user-panel-retry {
  display: flex;
  align-items: center;
  gap: 12px;
}

.user-panel-binding-form {
  align-items: stretch;
}

.user-panel-binding-form .user-panel-input {
  flex: 1;
  min-width: 0;
}

.user-panel-heading {
  justify-content: space-between;
  min-height: 56px;
  padding: 0 20px;
  border-bottom: 1px solid #e2e8f0;
}

.user-panel-title {
  overflow-wrap: anywhere;
  font-size: 18px;
  font-weight: 750;
}

.user-panel-close {
  display: grid;
  flex: 0 0 40px;
  height: 40px;
  margin: 0;
  padding: 0;
  place-items: center;
  background: transparent;
  color: #45546a;
}

.user-panel-scroll {
  flex: 1;
  height: 0;
}

.user-panel-body {
  display: grid;
  gap: 12px;
  padding: 18px 20px 28px;
}

.user-panel-label,
.user-panel-section-title,
.user-panel-vehicle-name {
  display: block;
  font-size: 14px;
  font-weight: 700;
}

.user-panel-input {
  width: 100%;
  height: 42px;
  padding: 0 12px;
  border: 1px solid #ccd7e3;
  border-radius: 8px;
  box-sizing: border-box;
  color: #172033;
  font-size: 14px;
}

.user-panel-picker {
  line-height: 40px;
}

.user-panel-meta,
.user-panel-billing,
.user-panel-section {
  display: grid;
  gap: 8px;
}

.user-panel-meta {
  padding: 14px;
  border-radius: 8px;
  background: #f3f7fa;
  color: #44536a;
  font-size: 13px;
  overflow-wrap: anywhere;
}

.user-panel-section {
  padding: 12px 0;
  border-bottom: 1px solid #e7edf3;
}

.user-panel-vehicle {
  padding: 10px 0;
  border-bottom: 1px solid #edf1f5;
}

.user-panel-billing,
.user-panel-note {
  display: block;
  margin-top: 4px;
  color: #58687b;
  font-size: 12px;
}

.user-panel-billing text {
  display: block;
  margin: 4px 0;
}

.user-panel-result {
  padding: 10px 12px;
  border-radius: 8px;
  background: #e8f5f1;
  color: #086957;
  font-size: 13px;
}

.user-panel-primary,
.user-panel-secondary {
  justify-self: start;
  min-height: 38px;
  margin: 0;
  padding: 0 14px;
  border: 1px solid #d7e1ea;
  border-radius: 8px;
  background: #fff;
  color: #096a74;
  font-size: 13px;
  font-weight: 600;
  line-height: 36px;
}

.user-panel-primary {
  border-color: #096a74;
  background: #096a74;
  color: #fff;
}

.user-panel-warning {
  color: #b42318;
}

.user-panel button::after {
  border: 0;
}
</style>
