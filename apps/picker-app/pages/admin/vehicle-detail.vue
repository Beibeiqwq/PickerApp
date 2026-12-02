<template>
  <UxShell title="车辆设置" active-tab="profile" show-back>
    <view class="ux-content edit-page">
      <view v-if="loading" class="state-card">正在加载车辆信息...</view>
      <template v-else-if="vehicle">
        <view class="hero-card">
          <view class="hero-icon"><UxIcon name="truck" :size="48" /></view>
          <view class="hero-copy">
            <text class="hero-title">{{ form.name || vehicle.name }}</text>
            <text v-if="vehicle.sn" class="hero-sub">SN：{{ vehicle.sn }}</text>
            <VehicleId :vehicle-id="vehicle.id" />
          </view>
          <text class="status-chip" :class="vehicle.status === 'active' ? 'active' : 'disabled'">{{ vehicle.status === 'active' ? '启用中' : '已禁用' }}</text>
        </view>

        <view class="ux-grid-two">
          <view class="section-card">
            <view class="section-heading"><text class="section-title">绑定码发放</text></view>
            <text class="row-note">将绑定码复制发给用户，用户可在「我的小车」中绑定车辆。</text>
            <VehicleId v-if="vehicle.bindingCode" :vehicle-id="vehicle.bindingCode" label="绑定码" />
            <text v-else class="field-label">尚未发放绑定码</text>
            <button class="secondary-button" :loading="issuingCode" :disabled="issuingCode" @click="confirmIssueBindingCode">
              {{ vehicle.bindingCode ? '重新发放绑定码' : '发放绑定码' }}
            </button>
          </view>

          <view class="section-card">
            <view class="section-heading"><text class="section-title">基础信息</text><text class="section-note">车辆名称和备注</text></view>
            <text class="field-label">车辆名称</text>
            <input v-model="form.name" class="form-input" placeholder="请输入车辆名称" />
            <text class="field-label">车辆 SN</text>
            <input :value="vehicle.sn" class="form-input disabled-input" disabled />
            <text class="field-label">全局备注</text>
            <textarea v-model="form.remark" class="form-textarea" placeholder="记录车辆位置、用途等信息" />
            <view class="status-row"><text class="field-label">车辆状态</text><switch :checked="form.status === 'active'" color="#0f8f99" @change="form.status = $event.detail.value ? 'active' : 'disabled'" /></view>
            <button class="primary-button" :loading="savingBase" @click="saveBase"><UxIcon name="check" :size="28" /><text>保存基础信息</text></button>
          </view>

          <view class="section-card">
            <view class="section-heading"><text class="section-title">自动扣费</text><text class="section-note">按天生成扣费记录</text></view>
            <view class="switch-row"><view><text class="row-title">启用自动扣费</text><text class="row-note">停用后不会生成新的扣费记录</text></view><switch :checked="billing.enabled" color="#0f8f99" @change="billing.enabled = Boolean($event.detail.value)" /></view>
            <text class="field-label">每日扣费金额（元）</text>
            <input v-model="billing.amountYuan" class="form-input" type="digit" placeholder="0.00" />
            <button class="secondary-button" :loading="savingBilling" @click="saveBilling">保存扣费设置</button>
          </view>

          <view class="section-card">
            <view class="section-heading"><text class="section-title">押金设置</text><text class="section-note">0 元表示无需押金</text></view>
            <view class="deposit-state"><text>当前状态</text><text class="deposit-value">{{ depositStatusText(vehicle.deposit_status) }}</text></view>
            <text class="field-label">押金金额（元）</text>
            <input v-model="deposit.amountYuan" class="form-input" type="digit" placeholder="0.00" />
            <text class="field-label">押金备注</text>
            <textarea v-model="deposit.remark" class="form-textarea" placeholder="押金说明" />
            <button class="secondary-button" :loading="savingDeposit" @click="saveDeposit">保存押金设置</button>
          </view>

          <view class="section-card security-card">
            <view class="section-heading"><text class="section-title">上报密钥</text><text class="section-note">设备向服务器上报状态时使用</text></view>
            <input v-model="secret" class="form-input" password placeholder="输入新的上报密钥" />
            <button class="secondary-button" :loading="savingKey" @click="saveKey">更新密钥</button>
          </view>
        </view>

        <button class="danger-button" :loading="deleting" @click="removeVehicle"><UxIcon name="trash" :size="28" /><text>移除车辆</text></button>
      </template>
      <view v-else class="state-card">未找到车辆信息</view>
    </view>
  </UxShell>
</template>

<script setup>
import { onMounted, reactive, ref } from 'vue'
import { onLoad } from '@dcloudio/uni-app'
import UxShell from '../../components/uxbox/UxShell.vue'
import UxIcon from '../../components/uxbox/UxIcon.vue'
import VehicleId from '../../components/uxbox/VehicleId.vue'
import { deleteVehicle, fetchAdminVehicles, issueVehicleBindingCode, setVehicleAuthKey, setVehicleBilling, setVehicleDeposit, updateVehicle } from '../../services/adminApi'

const vehicleId = ref('')
const vehicle = ref(null)
const loading = ref(true)
const savingBase = ref(false)
const savingBilling = ref(false)
const savingDeposit = ref(false)
const savingKey = ref(false)
const issuingCode = ref(false)
const deleting = ref(false)
const secret = ref('')
const form = reactive({ name: '', remark: '', status: 'active' })
const billing = reactive({ amountYuan: '0.00', enabled: true })
const deposit = reactive({ amountYuan: '0.00', remark: '' })

onLoad((options) => { vehicleId.value = options.id || options.vehicleId || '' })
onMounted(loadVehicle)

async function loadVehicle() {
  if (!vehicleId.value) { loading.value = false; return }
  try {
    const rows = await fetchAdminVehicles()
    const item = rows.find((row) => row.id === vehicleId.value)
    if (!item) return
    vehicle.value = item
    form.name = item.name || ''
    form.remark = item.remark || ''
    form.status = item.status || 'active'
    billing.amountYuan = centsToYuan(item.billing_amount_cents)
    billing.enabled = item.billing_enabled === undefined || item.billing_enabled === null || Number(item.billing_enabled) === 1
    deposit.amountYuan = centsToYuan(item.deposit_amount_cents)
    deposit.remark = item.deposit_remark || ''
  } catch (error) { uni.showToast({ title: error.message || '加载失败', icon: 'none' }) } finally { loading.value = false }
}

async function saveBase() { await runSave('基础信息已保存', setSaving('base'), () => updateVehicle(vehicleId.value, { name: form.name, remark: form.remark, status: form.status })) }
async function saveBilling() { const amountCents = yuanToCents(billing.amountYuan); if (amountCents < 0) return toast('扣费金额不合法'); await runSave('扣费设置已保存', setSaving('billing'), () => setVehicleBilling(vehicleId.value, { amountCents, enabled: billing.enabled })) }
async function saveDeposit() { const amountCents = yuanToCents(deposit.amountYuan); if (amountCents < 0) return toast('押金金额不合法'); await runSave('押金设置已保存', setSaving('deposit'), () => setVehicleDeposit(vehicleId.value, { amountCents, remark: deposit.remark })) }
async function saveKey() { if (!secret.value) return toast('请输入新的上报密钥'); await runSave('上报密钥已更新', setSaving('key'), () => setVehicleAuthKey(vehicleId.value, secret.value), () => { secret.value = '' }) }

function confirmIssueBindingCode() {
  if (issuingCode.value) return
  if (!vehicle.value.bindingCode) {
    generateBindingCode()
    return
  }
  uni.showModal({
    title: '重新发放绑定码',
    content: '新绑定码生效后，旧码立即失效。已绑定用户可以继续使用车辆。',
    confirmText: '重新发放',
    success: ({ confirm }) => {
      if (confirm) generateBindingCode()
    }
  })
}

async function generateBindingCode() {
  if (issuingCode.value) return
  issuingCode.value = true
  try {
    const { bindingCode } = await issueVehicleBindingCode(vehicleId.value)
    vehicle.value.bindingCode = bindingCode
    toast('绑定码已生成', 'success')
  } catch (error) {
    toast(error.message || '发放失败')
  } finally {
    issuingCode.value = false
  }
}

function setSaving(type) { return type === 'base' ? (value) => { savingBase.value = value } : type === 'billing' ? (value) => { savingBilling.value = value } : type === 'deposit' ? (value) => { savingDeposit.value = value } : (value) => { savingKey.value = value } }
async function runSave(message, setBusy, action, after = () => {}) { setBusy(true); try { await action(); after(); toast(message, 'success'); await loadVehicle() } catch (error) { toast(error.message || '保存失败') } finally { setBusy(false) } }
function removeVehicle() { uni.showModal({ title: '确认移除车辆', content: `移除 ${vehicle.value?.name || ''} 后，绑定关系、状态数据和上报密钥会一起删除。`, confirmText: '移除', confirmColor: '#d92d20', success: async (res) => { if (!res.confirm) return; deleting.value = true; try { await deleteVehicle(vehicleId.value); uni.navigateBack(); toast('车辆已移除', 'success') } catch (error) { toast(error.message || '移除失败') } finally { deleting.value = false } } }) }
function toast(title, icon = 'none') { uni.showToast({ title, icon }) }
function centsToYuan(value) { return (Number(value || 0) / 100).toFixed(2) }
function yuanToCents(value) { const number = Number(value); return Number.isFinite(number) && number >= 0 ? Math.round(number * 100) : -1 }
function depositStatusText(status) { return { paid: '已缴', unpaid: '未缴', refunded: '已退', waived: '无需押金' }[status] || '未配置' }
</script>

<style>
.edit-page { padding: 24rpx; }.hero-card, .section-card, .state-card { margin-bottom: 18rpx; padding: 24rpx; border: 1rpx solid #dfe8ef; border-radius: 20rpx; background: #fff; box-shadow: 0 8rpx 24rpx rgba(25,54,79,.05); box-sizing: border-box; }.hero-card { display: flex; align-items: center; gap: 16rpx; background: linear-gradient(135deg,#effbfb,#fff); }.hero-icon { width: 88rpx; height: 88rpx; border-radius: 22rpx; display: flex; align-items: center; justify-content: center; background: #d9f4f2; color: #0f8f99; }.hero-copy { flex: 1; min-width: 0; }.hero-title { display: block; color: #172033; font-size: 34rpx; font-weight: 900; }.hero-sub { display: block; margin-top: 7rpx; color: #7b8798; font-size: 21rpx; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }.status-chip { padding: 8rpx 12rpx; border-radius: 999rpx; font-size: 20rpx; font-weight: 800; }.status-chip.active { background: #dcfce7; color: #15803d; }.status-chip.disabled { background: #f1f5f9; color: #64748b; }.section-heading { display: flex; align-items: baseline; justify-content: space-between; margin-bottom: 18rpx; }.section-title { color: #172033; font-size: 29rpx; font-weight: 900; }.section-note { color: #8b96a6; font-size: 21rpx; }.field-label { display: block; margin-top: 14rpx; color: #526174; font-size: 22rpx; }.form-input, .form-textarea { width: 100%; margin-top: 8rpx; padding: 0 18rpx; border: 1rpx solid #dce5ed; border-radius: 14rpx; background: #f8fafc; color: #172033; font-size: 25rpx; box-sizing: border-box; }.form-input { height: 76rpx; line-height: 76rpx; }.form-textarea { min-height: 130rpx; padding-top: 16rpx; line-height: 1.5; }.disabled-input { color: #8b96a6; }.status-row, .switch-row, .deposit-state { display: flex; align-items: center; justify-content: space-between; gap: 16rpx; }.status-row { margin-top: 16rpx; padding-top: 16rpx; border-top: 1rpx solid #edf1f5; }.status-row .field-label { margin-top: 0; }.switch-row { padding: 16rpx 0; }.row-title, .row-note { display: block; }.row-title { color: #344054; font-size: 25rpx; font-weight: 800; }.row-note { margin-top: 5rpx; color: #8b96a6; font-size: 21rpx; }.deposit-state { margin: 4rpx 0 12rpx; color: #8b96a6; font-size: 22rpx; }.deposit-value { color: #0f8f99; font-weight: 800; }.primary-button, .secondary-button, .danger-button { height: 76rpx; margin: 20rpx 0 0; display: flex; align-items: center; justify-content: center; gap: 8rpx; border-radius: 16rpx; font-size: 25rpx; font-weight: 800; }.primary-button { background: #0f8f99; color: #fff; }.secondary-button { width: 100%; background: #e8f7f6; color: #0f747b; }.danger-button { width: calc(100% - 48rpx); margin: 0 24rpx 28rpx; background: #fff1f2; color: #c62828; }.state-card { min-height: 180rpx; display: flex; align-items: center; justify-content: center; color: #8b96a6; font-size: 25rpx; }
</style>
