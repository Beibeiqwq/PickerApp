import { PLATFORM } from '../config/platform'
// #ifdef APP-PLUS
import { getRuntimePlatformInfo } from '../config/platform'
import { getToken } from '../stores/session'
import { showForegroundPushNotice } from './messageNotifications'
import { isPushForCurrentUser, navigateByPushPayload, parsePushPayload } from '../utils/navigation'
import { checkSystemNotificationPermission, openSystemNotificationSettings, requestAndroidNotificationPermission } from '../utils/device'
// #endif
import { request } from './request'

export async function bindWechatAccount() {
  // #ifdef MP-WEIXIN
  const loginResult = await new Promise((resolve, reject) => {
    uni.login({
      provider: 'weixin',
      success: resolve,
      fail: reject
    })
  })
  if (!loginResult.code) throw new Error('未获取到微信登录凭证')
  return request({
    url: '/api/wechat/bind',
    method: 'POST',
    data: { code: loginResult.code }
  })
  // #endif
  return { bound: false, platform: PLATFORM }
}

export function fetchWechatSubscriptions() {
  // #ifdef MP-WEIXIN
  return request({
    url: '/api/wechat/subscriptions',
    method: 'GET'
  })
  // #endif
  return Promise.resolve({ configured: false, templates: [], platform: PLATFORM })
}

export async function requestWechatSubscriptions(templates) {
  // #ifdef MP-WEIXIN
  if (!templates) {
    const subscriptions = await fetchWechatSubscriptions()
    if (!subscriptions.configured) throw new Error('服务端尚未配置微信消息推送')
    templates = subscriptions.templates
  }
  const templateIds = (templates || []).map((item) => item.id).filter(Boolean).slice(0, 3)
  if (templateIds.length === 0) throw new Error('没有可订阅的微信消息模板')

  const response = await new Promise((resolve, reject) => {
    uni.requestSubscribeMessage({
      tmplIds: templateIds,
      success: resolve,
      fail: (error) => reject(new Error(error.errMsg || '微信订阅失败'))
    })
  })
  const results = {}
  templateIds.forEach((templateId) => {
    const status = response[templateId]
    if (['accept', 'reject', 'ban', 'filter'].includes(status)) {
      results[templateId] = status
    }
  })
  if (Object.keys(results).length === 0) throw new Error('没有有效的订阅结果')

  if (Object.values(results).includes('accept')) {
    await bindWechatAccount()
  } else if (!(await fetchWechatSubscriptions()).bound) {
    return results
  }
  await request({
    url: '/api/wechat/subscriptions',
    method: 'POST',
    data: { results }
  })
  return results
  // #endif
  return {}
}

// #ifdef APP-PLUS
const PUSH_CLIENT_KEY = 'picker_push_client_id'
let binding = null
let pushListening = false

function getPushClientId() {
  return new Promise((resolve, reject) => {
    const timeout = setTimeout(() => reject(new Error('获取推送设备 ID 超时')), 4000)
    uni.getPushClientId({
      success: ({ cid }) => cid ? resolve(cid) : reject(new Error('未获取到推送设备 ID')),
      fail: (error) => reject(new Error(error.errMsg || '获取推送设备 ID 失败')),
      complete: () => clearTimeout(timeout)
    })
  })
}

function appPushRequest(url, data, token = getToken()) {
  return request({
    url,
    method: data ? 'POST' : 'GET',
    data,
    timeout: 4000,
    token,
    redirectOnUnauthorized: false
  })
}
// #endif

// #ifdef APP-PLUS
async function bindAppPushAccount() {
  const token = getToken()
  if (!token) return { bound: false, platform: PLATFORM }
  if (binding?.token === token) return binding.promise
  const promise = (async () => {
    initAppPushListener()
    const clientId = await getPushClientId()
    if (getToken() !== token) return { bound: false, platform: PLATFORM }
    const device = getRuntimePlatformInfo()
    const result = await appPushRequest('/api/push/register-device', {
      clientId,
      platform: device.isIOS ? 'ios' : 'android',
      deviceBrand: device.brand,
      deviceModel: device.model,
      osVersion: device.osVersion
    }, token)
    if (getToken() === token) uni.setStorageSync(PUSH_CLIENT_KEY, clientId)
    return result
  })()
  binding = { token, promise }
  try {
    return await promise
  } finally {
    if (binding?.promise === promise) binding = null
  }
}
// #endif

export async function unbindPushAccount() {
  // #ifdef APP-PLUS
  const token = getToken()
  if (!token) return
  if (binding?.token === token) {
    await binding.promise.catch(() => {})
  }

  const clientId = uni.getStorageSync(PUSH_CLIENT_KEY)
  if (!clientId) return
  const result = await appPushRequest('/api/push/unregister-device', { clientId }, token)
  if (getToken() === token) uni.removeStorageSync(PUSH_CLIENT_KEY)
  return result
  // #endif
}

export async function fetchPushStatus() {
  // #ifdef MP-WEIXIN
  return fetchWechatSubscriptions()
  // #endif
  // #ifdef APP-PLUS
  const permission = checkSystemNotificationPermission()
  try {
    const data = await appPushRequest('/api/push/status')
    const clientId = uni.getStorageSync(PUSH_CLIENT_KEY)
    return {
      ...data,
      bound: Boolean(clientId && data.devices?.some((device) => device.clientId === clientId && device.enabled)),
      permission
    }
  } catch {
    return { configured: false, bound: false, permission }
  }
  // #endif
  return { configured: false, platform: PLATFORM }
}

export async function requestPushPermission(templates) {
  // #ifdef MP-WEIXIN
  return requestWechatSubscriptions(templates)
  // #endif
  // #ifdef APP-PLUS
  const permission = checkSystemNotificationPermission()
  if (!permission.granted) {
    if (permission.canRequest) {
      const result = await requestAndroidNotificationPermission()
      if (result === 'granted') return bindAppPushAccount()
      if (result === 'denied') throw new Error('未开启通知权限，可继续使用应用')
    }
    if (!(await openSystemNotificationSettings())) throw new Error('请在系统设置中开启通知')
    return { openedSettings: true }
  }
  return bindAppPushAccount()
  // #endif
  return { configured: false, platform: PLATFORM }
}

// #ifdef APP-PLUS
export function restoreAppPushListener() {
  if (typeof plus !== 'undefined' && plus.os.name === 'Android' && !uni.getStorageSync(PUSH_CLIENT_KEY)) return
  initAppPushListener()
}

function initAppPushListener() {
  if (pushListening || typeof uni.onPushMessage !== 'function') return
  pushListening = true
  uni.onPushMessage(({ type, data }) => {
    let message = data
    if (typeof data === 'string') {
      try {
        message = JSON.parse(data)
      } catch {
        message = { content: data }
      }
    }
    const payload = parsePushPayload(message?.payload ?? message)
    if (type === 'click') {
      navigateByPushPayload(payload)
    } else if (type === 'receive' && getToken() && isPushForCurrentUser(payload)) {
      showForegroundPushNotice({
        id: payload.messageId,
        title: message?.title || payload?.title || '智捡管家',
        content: message?.content || payload?.content || '',
        payload
      })
    }
  })
}
// #endif
