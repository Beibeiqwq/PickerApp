import { request } from './request'
import { clearSession, setSession } from '../stores/session'
import { bindPushAccount, unbindPushAccount } from './pushApi'

export async function login(phone, password) {
  const data = await request({
    url: '/api/auth/login',
    method: 'POST',
    data: { phone, password }
  })
  setSession(data.token, data.user)
  void bindPushAccount().catch(() => {})
  return data.user
}

export async function loginWithWechatPhone(code) {
  const data = await request({
    url: '/api/auth/wechat-phone-login',
    method: 'POST',
    data: { code }
  })
  setSession(data.token, data.user)
  void bindPushAccount().catch(() => {})
  return data.user
}

export async function register({ displayName, phone, password, email }) {
  const data = await request({
    url: '/api/auth/register',
    method: 'POST',
    data: { displayName, phone, password, email }
  })
  setSession(data.token, data.user)
  void bindPushAccount().catch(() => {})
  return data.user
}

export async function fetchMe() {
  const data = await request({
    url: '/api/auth/me',
    method: 'GET'
  })
  return data.user
}

export async function logout() {
  try {
    await unbindPushAccount().catch(() => {})
    await request({
      url: '/api/auth/logout',
      method: 'POST'
    })
  } finally {
    clearSession()
  }
}
