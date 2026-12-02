import { request } from './request'
import { API_BASE_URL } from '../config/api'
import { clearSession, getToken } from '../stores/session'

export async function fetchHenhouses() {
  const data = await request({
    url: '/api/henhouses',
    method: 'GET'
  })
  return {
    items: data.items || [],
    stats: data.stats || { total: 0 }
  }
}

export async function fetchHenhouse(id) {
  const data = await request({
    url: `/api/henhouses/${id}`,
    method: 'GET'
  })
  return {
    data: data.data || null,
    vehicles: data.vehicles || [],
    stats: data.stats || {
      total: 0,
      online: 0,
      offline: 0,
      warning: 0,
      error: 0,
      averageBatteryPercent: null
    }
  }
}

export async function createHenhouse(payload) {
  return request({
    url: '/api/henhouses',
    method: 'POST',
    data: payload
  })
}

export async function updateHenhouse(id, payload) {
  return request({
    url: `/api/henhouses/${id}`,
    method: 'PUT',
    data: payload
  })
}

export async function deleteHenhouse(id) {
  return request({
    url: `/api/henhouses/${id}`,
    method: 'DELETE'
  })
}

export function uploadHenhouseImage(filePath) {
  const token = getToken()
  return new Promise((resolve, reject) => {
    uni.uploadFile({
      url: `${API_BASE_URL}/api/uploads/henhouse-image`,
      filePath,
      name: 'file',
      header: token ? { Authorization: `Bearer ${token}` } : {},
      success: (res) => {
        let data = {}
        try {
          data = typeof res.data === 'string' ? JSON.parse(res.data || '{}') : (res.data || {})
        } catch {
          data = {}
        }

        if (res.statusCode === 401) {
          clearSession()
          uni.reLaunch({ url: '/pages/login/login' })
          reject(new Error('登录已失效'))
          return
        }

        if (res.statusCode >= 200 && res.statusCode < 300) {
          resolve(data)
          return
        }

        reject(new Error(data.message || '上传失败'))
      },
      fail: (error) => {
        reject(error)
      }
    })
  })
}

export async function addHenhouseVehicle(henhouseId, vehicleId) {
  return request({
    url: `/api/henhouses/${henhouseId}/vehicles`,
    method: 'POST',
    data: { vehicleId }
  })
}

export async function removeHenhouseVehicle(henhouseId, vehicleId) {
  return request({
    url: `/api/henhouses/${henhouseId}/vehicles/${vehicleId}`,
    method: 'DELETE'
  })
}

export async function fetchMessages(vehicleId = '', options = {}) {
  const { items } = await fetchMessagePage({ vehicleId }, options)
  return items
}

export async function fetchMessagePage({ vehicleId, type, vehicleQuery, before, limit } = {}, options = {}) {
  const query = Object.entries({ vehicleId, type, vehicleQuery, before, limit })
    .filter(([, value]) => value)
    .map(([key, value]) => `${key}=${encodeURIComponent(value)}`)
    .join('&')
  const data = await request({
    url: query ? `/api/messages?${query}` : '/api/messages',
    method: 'GET',
    ...options
  })
  return { items: data.items || [], nextCursor: data.nextCursor || '' }
}

export async function markMessageRead(id) {
  return request({
    url: `/api/messages/${id}/read`,
    method: 'POST'
  })
}

export async function markAllMessagesRead() {
  return request({ url: '/api/messages/read-all', method: 'POST' })
}

export async function fetchSettings(options = {}) {
  const data = await request({
    url: '/api/settings',
    method: 'GET',
    ...options
  })
  return data.data
}

export async function updateSettings(payload) {
  return request({
    url: '/api/settings',
    method: 'PUT',
    data: payload
  })
}

export async function fetchAddresses() {
  const data = await request({
    url: '/api/addresses',
    method: 'GET'
  })
  return data.items || []
}

export async function createAddress(payload) {
  return request({
    url: '/api/addresses',
    method: 'POST',
    data: payload
  })
}

export async function updateAddress(id, payload) {
  return request({
    url: `/api/addresses/${id}`,
    method: 'PUT',
    data: payload
  })
}

export async function deleteAddress(id) {
  return request({
    url: `/api/addresses/${id}`,
    method: 'DELETE'
  })
}

export async function fetchDeposits(vehicleId = '') {
  const query = vehicleId ? `?vehicleId=${encodeURIComponent(vehicleId)}` : ''
  const data = await request({
    url: `/api/deposits${query}`,
    method: 'GET'
  })
  return data.items || []
}

export async function payVehicleDeposit(vehicleId) {
  const data = await request({
    url: `/api/deposits/${vehicleId}/pay`,
    method: 'POST'
  })
  return data.data
}

export async function requestVehicleDepositRefund(vehicleId) {
  const data = await request({
    url: `/api/deposits/${vehicleId}/refund-request`,
    method: 'POST'
  })
  return data.data
}

export async function fetchFaults(vehicleId = '') {
  const query = vehicleId ? `?vehicleId=${encodeURIComponent(vehicleId)}` : ''
  const data = await request({
    url: `/api/faults${query}`,
    method: 'GET'
  })
  return data.items || []
}

export async function fetchFault(id) {
  const data = await request({
    url: `/api/faults/${id}`,
    method: 'GET'
  })
  return data.data
}

export async function requestFaultSupport(id) {
  return request({
    url: `/api/faults/${id}/support-request`,
    method: 'POST'
  })
}

export async function requestPasswordResetCode(phone) {
  return request({
    url: '/api/password-reset/code',
    method: 'POST',
    data: { phone }
  })
}

export async function confirmPasswordReset(payload) {
  return request({
    url: '/api/password-reset/confirm',
    method: 'POST',
    data: payload
  })
}
