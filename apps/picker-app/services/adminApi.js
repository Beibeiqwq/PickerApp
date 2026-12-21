import { request } from './request'

function withQuery(url, keyword) {
  const q = String(keyword || '').trim()
  if (!q) return url
  return `${url}?q=${encodeURIComponent(q)}`
}

function withParams(url, params = {}) {
  const query = Object.entries(params)
    .filter(([, value]) => value !== undefined && value !== null && value !== '')
    .map(([key, value]) => `${encodeURIComponent(key)}=${encodeURIComponent(value)}`)
  return query.length ? `${url}?${query.join('&')}` : url
}

export async function fetchAdminUsers(keyword = '') {
  const data = await request({
    url: withQuery('/api/admin/users', keyword),
    method: 'GET'
  })
  return data.items || []
}

export function fetchAdminDashboard() {
  return request({ url: '/api/admin/dashboard', method: 'GET' })
}

export async function fetchAdminTransactions({ limit, offset, q, userId } = {}) {
  const data = await request({
    url: withParams('/api/admin/transactions', { limit, offset, q, userId }),
    method: 'GET'
  })
  return {
    items: data.items || [],
    page: data.page || { limit: Number(limit || 50), offset: Number(offset || 0), hasMore: false }
  }
}

export function backupAdminTransactions(userId = '') {
  return request({
    url: '/api/admin/transactions/backup',
    method: 'POST',
    data: userId ? { userId } : {}
  })
}

export function clearAdminTransactions(userId = '') {
  return request({
    url: '/api/admin/transactions',
    method: 'DELETE',
    data: userId ? { userId } : {}
  })
}

export async function fetchAdminDeposits({ status, q } = {}) {
  const data = await request({
    url: withParams('/api/admin/deposits', { status, q }),
    method: 'GET'
  })
  return {
    items: data.items || [],
    stats: data.stats || {
      vehicleCount: 0,
      totalAmountCents: 0,
      paidAmountCents: 0,
      unpaidCount: 0,
      paidCount: 0,
      refundedCount: 0,
      waivedCount: 0,
      pendingRefundCount: 0
    }
  }
}

export async function fetchAdminDepositRefunds(status = '', requestId = '') {
  const data = await request({
    url: withParams('/api/admin/deposit-refunds', { status, requestId }),
    method: 'GET'
  })
  return data.items || []
}

export async function reviewAdminDepositRefund(requestId, action, remark = '') {
  const data = await request({
    url: `/api/admin/deposit-refunds/${requestId}/review`,
    method: 'PUT',
    data: { action, remark }
  })
  return data.data
}

export async function publishAnnouncement(payload) {
  return request({
    url: '/api/admin/announcements',
    method: 'POST',
    data: payload
  })
}

export async function updateAdminFaultStatus(faultId, status) {
  const data = await request({
    url: `/api/admin/faults/${faultId}/status`,
    method: 'PUT',
    data: { status }
  })
  return data.data
}

export async function createUser(payload) {
  return request({
    url: '/api/admin/users',
    method: 'POST',
    data: payload
  })
}

export async function updateUser(userId, payload) {
  return request({
    url: `/api/admin/users/${userId}`,
    method: 'PUT',
    data: payload
  })
}

export async function deleteUser(userId) {
  return request({
    url: `/api/admin/users/${userId}`,
    method: 'DELETE'
  })
}

export async function bindUserVehicles(userId, vehicleIds) {
  return request({
    url: `/api/admin/users/${userId}/vehicles`,
    method: 'POST',
    data: { vehicleIds }
  })
}

export function bindUserVehicleByCode(userId, bindingCode) {
  return request({
    url: `/api/admin/users/${encodeURIComponent(userId)}/vehicles/bind`,
    method: 'POST',
    data: { bindingCode }
  })
}

export function unbindUserVehicle(userId, vehicleId) {
  return request({
    url: `/api/admin/users/${encodeURIComponent(userId)}/vehicles/${encodeURIComponent(vehicleId)}`,
    method: 'DELETE'
  })
}

export async function setUserBalance(userId, balanceCents) {
  return request({
    url: `/api/admin/users/${userId}/balance`,
    method: 'POST',
    data: { balanceCents }
  })
}

export function rechargeUserBalance(userId, amountCents) {
  return request({
    url: `/api/admin/users/${encodeURIComponent(userId)}/balance/recharge`,
    method: 'POST',
    data: { amountCents }
  })
}

export function deductUserBalance(userId, amountCents) {
  return request({
    url: `/api/admin/users/${encodeURIComponent(userId)}/balance/deduct`,
    method: 'POST',
    data: { amountCents }
  })
}

export async function clearUserOverdue(userId) {
  return request({
    url: `/api/admin/users/${userId}/overdue/clear`,
    method: 'POST'
  })
}

export async function fetchAdminVehicles(keyword = '') {
  const data = await request({
    url: withQuery('/api/admin/vehicles', keyword),
    method: 'GET'
  })
  return data.items || []
}

export async function createVehicle(payload) {
  return request({
    url: '/api/admin/vehicles',
    method: 'POST',
    data: payload
  })
}

export async function updateVehicle(vehicleId, payload) {
  return request({
    url: `/api/admin/vehicles/${vehicleId}`,
    method: 'PUT',
    data: payload
  })
}

export async function deleteVehicle(vehicleId) {
  return request({
    url: `/api/admin/vehicles/${vehicleId}`,
    method: 'DELETE'
  })
}

export async function issueVehicleBindingCode(vehicleId) {
  return request({
    url: `/api/admin/vehicles/${encodeURIComponent(vehicleId)}/binding-code`,
    method: 'POST'
  })
}

export async function setVehicleAuthKey(vehicleId, secret) {
  return request({
    url: `/api/admin/vehicles/${vehicleId}/auth-key`,
    method: 'POST',
    data: { secret }
  })
}

export function fetchVehicleStudioRelay(vehicleId) {
  return request({
    url: `/api/admin/vehicles/${encodeURIComponent(vehicleId)}/studio-relay`,
    method: 'GET'
  })
}

export function setVehicleStudioRelay(vehicleId, token) {
  return request({
    url: `/api/admin/vehicles/${encodeURIComponent(vehicleId)}/studio-relay`,
    method: 'POST',
    data: { token }
  })
}

export function disableVehicleStudioRelay(vehicleId) {
  return request({
    url: `/api/admin/vehicles/${encodeURIComponent(vehicleId)}/studio-relay/disable`,
    method: 'POST'
  })
}

export function fetchVehicleStudioRemoteToken(vehicleId) {
  return request({
    url: `/api/admin/vehicles/${encodeURIComponent(vehicleId)}/studio-remote-token`,
    method: 'GET'
  })
}

export function setVehicleStudioRemoteToken(vehicleId, token) {
  return request({
    url: `/api/admin/vehicles/${encodeURIComponent(vehicleId)}/studio-remote-token`,
    method: 'POST',
    data: { token }
  })
}

export async function setVehicleBilling(vehicleId, payload) {
  return request({
    url: `/api/admin/vehicles/${vehicleId}/billing`,
    method: 'POST',
    data: payload
  })
}

export async function setVehicleDeposit(vehicleId, payload) {
  return request({
    url: `/api/admin/vehicles/${vehicleId}/deposit`,
    method: 'POST',
    data: payload
  })
}

export async function fetchAdminFeatures() {
  const result = await request({ url: '/api/admin/features', method: 'GET' })
  return result.data
}

export async function setAdminFeature(key, enabled) {
  const result = await request({
    url: `/api/admin/features/${key}`,
    method: 'PUT',
    data: { enabled }
  })
  return result.data
}

export function setAdminUserVehicleLease(userId, vehicleId, leaseExpiresAt) {
  return request({
    url: `/api/admin/users/${encodeURIComponent(userId)}/vehicles/${encodeURIComponent(vehicleId)}/lease`,
    method: 'PUT',
    data: { leaseExpiresAt }
  })
}
