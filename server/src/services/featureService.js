import { query } from '../db.js'
import { httpError } from '../utils/httpError.js'

const featureDefaults = Object.freeze({
  publicRegistration: true,
  simulatedRecharge: false,
  selfVehicleBinding: true,
  selfLeaseEditing: true,
  selfPhoneChange: false,
  selfPasswordReset: false
})
const editableFeatures = new Set([
  'publicRegistration', 'simulatedRecharge', 'selfVehicleBinding', 'selfLeaseEditing'
])

export async function loadDefaultCustomerId(execute = query) {
  const [customer] = await execute(
    'SELECT id FROM customers WHERE status = ? ORDER BY created_at ASC, id ASC LIMIT 1',
    ['active']
  )
  return customer?.id ?? null
}

export async function isFeatureEnabled(customerId, key, execute = query) {
  if (!editableFeatures.has(key) || !customerId) return featureDefaults[key]
  const [setting] = await execute(
    'SELECT enabled FROM customer_feature_settings WHERE customer_id = ? AND feature_key = ?',
    [customerId, key]
  )
  return setting ? Number(setting.enabled) === 1 : featureDefaults[key]
}

export async function loadCustomerFeatures(customerId) {
  const rows = await query(
    'SELECT feature_key, enabled FROM customer_feature_settings WHERE customer_id = ?',
    [customerId]
  )
  const features = { ...featureDefaults }
  for (const { feature_key: key, enabled } of rows) {
    if (editableFeatures.has(key)) features[key] = Number(enabled) === 1
  }
  return features
}

export async function updateCustomerFeature(customerId, key, enabled) {
  if (!editableFeatures.has(key)) throw httpError(400, '该功能当前无法切换')
  if (typeof enabled !== 'boolean') throw httpError(400, '请选择开启或关闭')
  if (key === 'publicRegistration' && customerId !== await loadDefaultCustomerId()) {
    throw httpError(403, '公开注册由默认客户管理员管理')
  }
  await query(
    'INSERT INTO customer_feature_settings (customer_id, feature_key, enabled) VALUES (?, ?, ?) ' +
      'ON DUPLICATE KEY UPDATE enabled = VALUES(enabled)',
    [customerId, key, enabled ? 1 : 0]
  )
}
