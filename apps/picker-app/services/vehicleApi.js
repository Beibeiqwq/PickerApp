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
