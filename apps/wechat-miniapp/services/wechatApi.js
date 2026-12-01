import { request } from './request'

export async function bindWechatAccount() {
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
}

export function fetchWechatSubscriptions() {
  return request({
    url: '/api/wechat/subscriptions',
    method: 'GET'
  })
}

export async function requestWechatSubscriptions() {
  await bindWechatAccount()
  const subscriptions = await fetchWechatSubscriptions()
  if (!subscriptions.configured) throw new Error('服务端尚未配置微信消息推送')

  const templateIds = (subscriptions.templates || []).map((item) => item.id).filter(Boolean)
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

  await request({
    url: '/api/wechat/subscriptions',
    method: 'POST',
    data: { results }
  })
  return results
}
