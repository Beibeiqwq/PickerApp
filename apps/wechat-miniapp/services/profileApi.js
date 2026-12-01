import { request } from './request'
import { updateCurrentUser } from '../stores/session'

export async function fetchProfile() {
  const data = await request({
    url: '/api/me/profile',
    method: 'GET'
  })
  return data.data
}

export async function updateProfile(payload) {
  const data = await request({
    url: '/api/me/profile',
    method: 'PUT',
    data: payload
  })
  const profile = data.data
  updateCurrentUser(profile)
  return profile
}

export async function requestPhoneCode(phone) {
  return request({
    url: '/api/me/phone-code',
    method: 'POST',
    data: { phone }
  })
}

export async function fetchBilling() {
  const data = await request({
    url: '/api/me/billing',
    method: 'GET'
  })
  return data.data
}

export async function fetchTransactions({ limit, offset, type } = {}) {
  const params = []
  if (limit !== undefined) params.push(`limit=${encodeURIComponent(limit)}`)
  if (offset !== undefined) params.push(`offset=${encodeURIComponent(offset)}`)
  if (type) params.push(`type=${encodeURIComponent(type)}`)
  const query = params.length > 0 ? `?${params.join('&')}` : ''
  const data = await request({
    url: `/api/me/transactions${query}`,
    method: 'GET'
  })
  return {
    items: data.items || [],
    page: data.page || { limit: Number(limit || 50), offset: Number(offset || 0), hasMore: false }
  }
}

export async function createRechargeOrder(amountCents, paymentMethod = 'wechat') {
  const amount = Number(amountCents)
  if (!Number.isInteger(amount) || amount <= 0) {
    throw new Error('充值金额不合法')
  }
  const data = await request({
    url: '/api/me/recharge',
    method: 'POST',
    data: { amountCents: amount, paymentMethod }
  })
  return data.data
}
