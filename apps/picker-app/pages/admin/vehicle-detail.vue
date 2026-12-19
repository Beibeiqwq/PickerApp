<template>
  <UxShell title="车辆设置" active-tab="profile" show-back>
    <view class="ux-content edit-page">
      <view v-if="loading" class="state-card">正在加载车辆信息...</view>
      <template v-else-if="vehicle">
        <view class="vehicle-summary">
          <view class="summary-icon"><UxIcon name="truck" :size="44" /></view>
          <view class="summary-main">
            <view class="summary-heading">
              <text class="vehicle-title">{{ form.name || vehicle.name }}</text>
              <text class="status-chip" :class="vehicle.status === 'active' ? 'active' : 'disabled'">
                {{ vehicle.status === 'active' ? '启用中' : '已禁用' }}
              </text>
            </view>
            <view class="summary-identifiers">
              <text v-if="vehicle.sn" class="vehicle-sn">SN：{{ vehicle.sn }}</text>
              <VehicleId :vehicle-id="vehicle.id" />
            </view>
          </view>
        </view>

        <view class="settings-grid">
          <view class="section-card base-settings">
            <view class="section-heading">
              <UxIcon name="edit" :size="34" />
              <text class="section-title">基础信息</text>
            </view>
            <view class="section-body base-fields">
              <view class="base-controls">
                <view class="field">
                  <text class="field-label">车辆名称</text>
                  <input v-model="form.name" class="form-input" placeholder="请输入车辆名称" aria-label="车辆名称" />
                </view>
                <view class="setting-row">
                  <text class="field-label">启用车辆</text>
                  <switch :checked="form.status === 'active'" color="#0f8f99" aria-label="启用车辆" @change="form.status = $event.detail.value ? 'active' : 'disabled'" />
                </view>
              </view>
              <view class="field">
                <text class="field-label">全局备注</text>
                <textarea v-model="form.remark" class="form-textarea" placeholder="记录车辆位置、用途等信息" aria-label="全局备注" />
              </view>
            </view>
            <view class="section-actions">
              <button class="settings-button settings-primary" :loading="savingBase" @click="saveBase">保存基础信息</button>
            </view>
          </view>

          <view class="section-card">
            <view class="section-heading">
              <UxIcon name="hash" :size="34" />
              <text class="section-title">绑定码发放</text>
            </view>
            <view class="section-body">
              <text class="row-note">用户可在「我的小车」中输入绑定码绑定车辆。</text>
              <view class="binding-value">
                <VehicleId v-if="vehicle.bindingCode" :vehicle-id="vehicle.bindingCode" label="绑定码" />
                <text v-else class="row-note">尚未发放绑定码</text>
              </view>
            </view>
            <view class="section-actions">
              <button class="settings-button secondary-button" :loading="issuingCode" :disabled="issuingCode" @click="confirmIssueBindingCode">
                {{ vehicle.bindingCode ? '重新发放绑定码' : '发放绑定码' }}
              </button>
            </view>
          </view>

          <view class="section-card">
            <view class="section-heading">
              <UxIcon name="activity" :size="34" />
              <text class="section-title">上报密钥</text>
            </view>
            <view class="section-body">
              <text class="row-note">设备向服务器上报状态时使用。</text>
              <input v-model="secret" class="form-input" password placeholder="输入新的上报密钥" aria-label="新的上报密钥" />
            </view>
            <view class="section-actions">
              <button class="settings-button secondary-button" :loading="savingKey" @click="saveKey">更新密钥</button>
            </view>
          </view>

          <view class="section-card">
            <view class="section-heading">
              <UxIcon name="activity" :size="34" />
              <text class="section-title">Studio Relay 中继</text>
              <text class="status-chip" :class="relayStatus.enabled ? 'active' : 'disabled'">
                {{ relayStatus.online ? '在线' : relayStatus.enabled ? '已启用' : '未启用' }}
              </text>
            </view>
            <view class="section-body">
              <text class="row-note">车端使用主动 WSS 连接。已保存令牌只显示配置状态，轮换后旧连接会立即断开。</text>
              <input v-model="relayToken" class="form-input" password placeholder="输入新的中继令牌（至少 8 个字符）" aria-label="新的 Studio Relay 令牌" />
            </view>
            <view class="section-actions">
              <button class="settings-button secondary-button" :loading="savingRelay" :disabled="savingRelay" @click="saveRelay">
                {{ relayStatus.configured ? '替换中继令牌' : '设置中继令牌' }}
              </button>
              <button v-if="relayStatus.enabled" class="settings-button settings-danger" :loading="savingRelay" :disabled="savingRelay" @click="disableRelay">
                禁用中继
              </button>
            </view>
          </view>

          <view class="section-card">
            <view class="section-heading">
              <UxIcon name="activity" :size="34" />
              <text class="section-title">Studio 远程令牌</text>
              <text class="status-chip" :class="remoteTokenStatus.configured ? 'active' : 'disabled'">
                {{ remoteTokenStatus.configured ? '已配置' : remoteTokenStatus.available ? '未配置' : '未接入网关' }}
              </text>
            </view>
            <view class="section-body">
              <text class="row-note">用于云端向车端 Studio 服务注入认证。首次保存会按车辆 UUID 自动创建 tokenFile，已保存令牌不会回显。</text>
              <text v-if="!remoteTokenStatus.editable" class="row-note">Studio 网关尚未启用，暂时不能保存远程令牌。</text>
              <input v-model="remoteToken" class="form-input" password placeholder="输入新的远程令牌（至少 32 个字符）" aria-label="新的 Studio 远程令牌" :disabled="!remoteTokenStatus.editable || savingRemoteToken" />
            </view>
            <view class="section-actions">
              <button class="settings-button secondary-button" :loading="savingRemoteToken" :disabled="!remoteTokenStatus.editable || savingRemoteToken" @click="saveRemoteToken">
                {{ remoteTokenStatus.configured ? '替换远程令牌' : '设置远程令牌' }}
              </button>
            </view>
          </view>

          <view class="section-card billing-settings">
            <view class="section-heading">
              <UxIcon name="calendar" :size="34" />
              <text class="section-title">自动扣费</text>
            </view>
            <view class="section-body">
              <view class="field">
                <text class="field-label">每日扣费金额（元）</text>
                <input v-model="billing.amountYuan" class="form-input" type="digit" placeholder="0.00" aria-label="每日扣费金额" />
                <text class="row-note">启用后按天生成扣费记录。</text>
              </view>
              <view class="setting-row">
                <text class="field-label">启用自动扣费</text>
                <switch :checked="billing.enabled" color="#0f8f99" aria-label="启用自动扣费" @change="billing.enabled = Boolean($event.detail.value)" />
              </view>
            </view>
            <view class="section-actions">
              <button class="settings-button secondary-button" :loading="savingBilling" @click="saveBilling">保存扣费设置</button>
            </view>
          </view>

          <view class="section-card deposit-settings">
            <view class="section-heading">
              <UxIcon name="wallet" :size="34" />
              <text class="section-title">押金设置</text>
              <text class="status-chip deposit-chip">{{ depositStatusText(vehicle.deposit_status) }}</text>
            </view>
            <view class="section-body">
              <view class="field">
                <text class="field-label">押金金额（元）</text>
                <input v-model="deposit.amountYuan" class="form-input" type="digit" placeholder="0.00" aria-label="押金金额" />
                <text class="row-note">0 元表示无需押金。</text>
              </view>
              <view class="field">
                <text class="field-label">押金备注</text>
                <textarea v-model="deposit.remark" class="form-textarea" placeholder="押金说明" aria-label="押金备注" />
              </view>
            </view>
            <view class="section-actions">
              <button class="settings-button secondary-button" :loading="savingDeposit" @click="saveDeposit">保存押金设置</button>
            </view>
          </view>
        </view>

        <view class="remove-card">
          <view>
            <text class="section-title">移除车辆</text>
            <text class="row-note">移除后会删除车辆绑定关系、状态数据和上报密钥。</text>
          </view>
          <button class="settings-button settings-danger" :loading="deleting" @click="removeVehicle">
            <UxIcon name="trash" :size="28" /><text>移除车辆</text>
          </button>
        </view>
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
import { deleteVehicle, disableVehicleStudioRelay, fetchAdminVehicles, fetchVehicleStudioRelay, fetchVehicleStudioRemoteToken, issueVehicleBindingCode, setVehicleAuthKey, setVehicleBilling, setVehicleDeposit, setVehicleStudioRelay, setVehicleStudioRemoteToken, updateVehicle } from '../../services/adminApi'

const vehicleId = ref('')
const vehicle = ref(null)
const loading = ref(true)
const savingBase = ref(false)
const savingBilling = ref(false)
const savingDeposit = ref(false)
const savingKey = ref(false)
const savingRelay = ref(false)
const savingRemoteToken = ref(false)
const issuingCode = ref(false)
const deleting = ref(false)
const secret = ref('')
const relayToken = ref('')
const relayStatus = ref({ configured: false, enabled: false, online: false })
const remoteToken = ref('')
const remoteTokenStatus = ref({ available: false, configured: false, editable: false, mode: null })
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
    const [relayStatusValue, remoteTokenStatusValue] = await Promise.all([
      fetchVehicleStudioRelay(vehicleId.value),
      fetchVehicleStudioRemoteToken(vehicleId.value)
    ])
    relayStatus.value = relayStatusValue
    remoteTokenStatus.value = remoteTokenStatusValue
  } catch (error) { uni.showToast({ title: error.message || '加载失败', icon: 'none' }) } finally { loading.value = false }
}

async function saveBase() { await runSave('基础信息已保存', setSaving('base'), () => updateVehicle(vehicleId.value, { name: form.name, remark: form.remark, status: form.status })) }
async function saveBilling() { const amountCents = yuanToCents(billing.amountYuan); if (amountCents < 0) return toast('扣费金额不合法'); await runSave('扣费设置已保存', setSaving('billing'), () => setVehicleBilling(vehicleId.value, { amountCents, enabled: billing.enabled })) }
async function saveDeposit() { const amountCents = yuanToCents(deposit.amountYuan); if (amountCents < 0) return toast('押金金额不合法'); await runSave('押金设置已保存', setSaving('deposit'), () => setVehicleDeposit(vehicleId.value, { amountCents, remark: deposit.remark })) }
async function saveKey() { if (!secret.value) return toast('请输入新的上报密钥'); await runSave('上报密钥已更新', setSaving('key'), () => setVehicleAuthKey(vehicleId.value, secret.value), () => { secret.value = '' }) }
async function saveRelay() {
  if (relayToken.value.length < 8) return toast('中继令牌至少需要 8 个字符')
  await runSave('Studio Relay 令牌已保存', (value) => { savingRelay.value = value }, () => setVehicleStudioRelay(vehicleId.value, relayToken.value), () => { relayToken.value = '' })
}
async function saveRemoteToken() {
  const token = remoteToken.value.trim()
  if (token.length < 32) return toast('远程令牌至少需要 32 个字符')
  await runSave('Studio 远程令牌已保存', (value) => { savingRemoteToken.value = value }, () => setVehicleStudioRemoteToken(vehicleId.value, token), () => { remoteToken.value = '' })
}
function disableRelay() {
  uni.showModal({
    title: '禁用 Studio Relay',
    content: '禁用后车端中继连接会立即断开。',
    confirmText: '禁用',
    success: async ({ confirm }) => {
      if (!confirm) return
      savingRelay.value = true
      try {
        await disableVehicleStudioRelay(vehicleId.value)
        await loadVehicle()
        toast('Studio Relay 已禁用', 'success')
      } catch (error) {
        toast(error.message || '禁用失败')
      } finally {
        savingRelay.value = false
      }
    }
  })
}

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

<style scoped>
.edit-page {
  display: grid;
  gap: 16px;
}

.vehicle-summary,
.section-card,
.remove-card,
.state-card {
  min-width: 0;
  border: 1px solid #dfe8ef;
  border-radius: 14px;
  background: #fff;
  box-shadow: 0 4px 14px rgba(25, 54, 79, .04);
  box-sizing: border-box;
}

.vehicle-summary {
  display: flex;
  align-items: flex-start;
  gap: 14px;
  padding: 18px;
  background: linear-gradient(110deg, #edf9f9, #fff 65%);
}

.summary-icon {
  display: grid;
  place-items: center;
  flex: 0 0 44px;
  height: 44px;
  border-radius: 12px;
  background: #d9f1f1;
  color: #096a74;
}

.summary-main {
  flex: 1;
  min-width: 0;
}

.summary-heading,
.summary-identifiers {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 6px 12px;
}

.vehicle-title {
  color: #172033;
  font-size: 23px;
  font-weight: 800;
  line-height: 1.3;
  word-break: break-word;
}

.status-chip {
  flex-shrink: 0;
  padding: 4px 9px;
  border-radius: 999px;
  background: #f1f5f9;
  color: #475569;
  font-size: 12px;
  font-weight: 700;
}

.status-chip.active {
  background: #dcfce7;
  color: #166534;
}

.summary-identifiers {
  margin-top: 8px;
  row-gap: 2px;
}

.vehicle-sn {
  color: #526174;
  font-size: 13px;
  word-break: break-all;
}

.settings-grid {
  display: grid;
  gap: 16px;
  min-width: 0;
}

.section-card {
  display: flex;
  flex-direction: column;
}

.section-heading,
.section-actions,
.section-body {
  padding: 14px 16px;
}

.section-heading,
.setting-row {
  display: flex;
  align-items: center;
  gap: 10px;
}

.section-heading {
  min-height: 52px;
  box-sizing: border-box;
  border-bottom: 1px solid #edf1f5;
  color: #096a74;
}

.section-title {
  color: #172033;
  font-size: 16px;
  font-weight: 750;
  line-height: 1.4;
}

.deposit-chip {
  margin-left: auto;
}

.section-body {
  display: grid;
  align-content: start;
  gap: 14px;
}

.base-controls {
  display: grid;
  gap: 14px;
  min-width: 0;
}

.field {
  display: grid;
  gap: 6px;
  min-width: 0;
}

.field-label {
  color: #344054;
  font-size: 13px;
  font-weight: 650;
}

.row-note {
  display: block;
  color: #526174;
  font-size: 13px;
  line-height: 1.5;
}

.setting-row {
  justify-content: space-between;
  min-height: 40px;
  padding: 8px 12px;
  border: 1px solid #e5edf2;
  border-radius: 8px;
  background: #f8fafc;
}

.setting-row switch {
  flex-shrink: 0;
}

.binding-value {
  display: flex;
  align-items: center;
  min-height: 42px;
  padding: 8px 12px;
  box-sizing: border-box;
  border: 1px solid #dcebec;
  border-radius: 8px;
  background: #f2faf9;
}

.form-input,
.form-textarea {
  width: 100%;
  min-height: 42px;
  padding: 0 12px;
  border: 1px solid #cdd9e4;
  border-radius: 8px;
  background: #fff;
  color: #172033;
  font-size: 14px;
  box-sizing: border-box;
}

.form-textarea {
  height: 82px;
  padding: 9px 12px;
  line-height: 1.5;
}

.section-actions {
  display: flex;
  justify-content: flex-end;
  margin-top: auto;
  border-top: 1px solid #edf1f5;
  background: #fafcfd;
  border-radius: 0 0 14px 14px;
}

.settings-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  min-height: 40px;
  min-width: 124px;
  margin: 0;
  padding: 0 14px;
  border-radius: 8px;
  font-size: 13px;
  font-weight: 700;
  line-height: 1.35;
}

.settings-button::after {
  border: 0;
}

.settings-primary {
  background: #096a74;
  color: #fff;
}

.secondary-button {
  border: 1px solid #cfe3e7;
  background: #f0f8f8;
  color: #096a74;
}

.remove-card {
  display: flex;
  flex-wrap: wrap;
  justify-content: space-between;
  align-items: center;
  gap: 12px 16px;
  padding: 16px;
  border-color: #f1d6d6;
}

.remove-card .row-note {
  margin-top: 4px;
}

.settings-danger {
  border: 1px solid #f1d6d6;
  background: #fff5f5;
  color: #b42318;
}

.state-card {
  padding: 36px 16px;
  color: #526174;
  font-size: 14px;
  text-align: center;
}

@media (min-width: 960px) {
  .settings-grid,
  .base-fields {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }

  .base-settings {
    grid-column: 1 / -1;
  }

  .base-fields {
    align-items: stretch;
    align-content: normal;
    column-gap: 16px;
  }

  .base-fields > .field {
    grid-template-rows: auto 1fr;
  }

  .base-fields .form-textarea {
    height: 100%;
  }

  .section-heading,
  .section-actions,
  .section-body,
  .remove-card {
    padding-inline: 20px;
  }
}

@media (max-width: 480px) {
  .section-actions .settings-button,
  .remove-card .settings-button {
    width: 100%;
  }
}
</style>
