import { request } from './request'

export async function fetchVehicles(options = {}) {
  const params = []
  if (options.henhouseId) {
    params.push(`henhouseId=${encodeURIComponent(options.henhouseId)}`)
  }
  if (options.unassigned) {
    params.push('unassigned=1')
  }
  const query = params.length ? `?${params.join('&')}` : ''
  const data = await request({
    url: `/api/vehicles${query}`,
    method: 'GET'
  })
  return {
    items: data.items || [],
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

export async function fetchVehicleStatus(vehicleId) {
  const data = await request({
    url: `/api/vehicles/${vehicleId}/status`,
    method: 'GET'
  })
  return data.data
}

export async function fetchVehicleRouteMap(vehicleId, mapId) {
  return request({
    url: '/api/vehicles/' + encodeURIComponent(vehicleId) + '/route-maps/' + encodeURIComponent(mapId),
    method: 'GET'
  })
}

export async function fetchVehicleRouteMapImage(vehicleId, mapId) {
  const { API_BASE_URL } = await import('../config/api')
  const { getToken } = await import('../stores/session')
  return new Promise((resolve, reject) => {
    uni.request({
      url: API_BASE_URL + '/api/vehicles/' + encodeURIComponent(vehicleId) + '/route-maps/' + encodeURIComponent(mapId) + '/image',
      method: 'GET',
      responseType: 'arraybuffer',
      header: { Authorization: 'Bearer ' + getToken() },
      success: (res) => {
        if (res.statusCode < 200 || res.statusCode >= 300) {
          const error = new Error(res.data?.message || '地图图片加载失败')
          error.statusCode = res.statusCode
          reject(error)
          return
        }
        const base64 = typeof uni.arrayBufferToBase64 === 'function'
          ? uni.arrayBufferToBase64(res.data)
          : browserBase64(res.data)
        resolve('data:image/png;base64,' + base64)
      },
      fail: reject
    })
  })
}

function browserBase64(buffer) {
  if (typeof btoa !== 'function') throw new Error('当前平台无法解码地图图片')
  const bytes = new Uint8Array(buffer)
  let binary = ''
  bytes.forEach((byte) => { binary += String.fromCharCode(byte) })
  return btoa(binary)
}

export async function bindVehicleByCode(bindingCode, leaseExpiresAt) {
  const data = { bindingCode }
  if (leaseExpiresAt !== undefined) {
    data.leaseExpiresAt = leaseExpiresAt
  }
  return request({
    url: '/api/vehicles/bind',
    method: 'POST',
    data
  })
}

export async function updateVehicleLease(vehicleId, leaseExpiresAt) {
  return request({
    url: `/api/vehicles/${vehicleId}/lease`,
    method: 'PUT',
    data: { leaseExpiresAt }
  })
}

export async function updateMyVehicleRemark(vehicleId, remark) {
  return request({
    url: `/api/vehicles/${vehicleId}/remark`,
    method: 'PUT',
    data: { remark }
  })
}
