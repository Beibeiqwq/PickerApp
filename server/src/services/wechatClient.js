import { config } from '../config.js'

const REQUEST_TIMEOUT_MS = 8000
let accessTokenCache = null

export async function code2Session(code, fetchImpl = globalThis.fetch) {
  ensureWechatConfigured()
  const url = new URL('https://api.weixin.qq.com/sns/jscode2session')
  url.searchParams.set('appid', config.wechat.appId)
  url.searchParams.set('secret', config.wechat.appSecret)
  url.searchParams.set('js_code', code)
  url.searchParams.set('grant_type', 'authorization_code')

  const result = await requestJson(url, {}, fetchImpl)
  if (result.errcode || !result.openid) {
    throw wechatError(result, '微信登录凭证校验失败')
  }
  return result
}

export async function getStableAccessToken(forceRefresh = false, fetchImpl = globalThis.fetch) {
  ensureWechatConfigured()
  if (!forceRefresh && accessTokenCache?.expiresAt > Date.now() + 60 * 1000) {
    return accessTokenCache.token
  }

  const result = await requestJson(
    'https://api.weixin.qq.com/cgi-bin/stable_token',
    {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({
        grant_type: 'client_credential',
        appid: config.wechat.appId,
        secret: config.wechat.appSecret,
        force_refresh: forceRefresh
      })
    },
    fetchImpl
  )
  if (result.errcode || !result.access_token) {
    throw wechatError(result, '获取微信接口调用凭据失败')
  }

  accessTokenCache = {
    token: result.access_token,
    expiresAt: Date.now() + Math.max(60, Number(result.expires_in || 7200) - 60) * 1000
  }
  return accessTokenCache.token
}

export async function sendSubscribeMessage(payload, fetchImpl = globalThis.fetch) {
  return requestWithAccessToken(
    (token) => postSubscribeMessage(token, payload, fetchImpl),
    fetchImpl
  )
}

export async function getPhoneNumberByCode(code, fetchImpl = globalThis.fetch) {
  const phoneCode = String(code || '').trim()
  if (!phoneCode) {
    const error = new Error('微信手机号动态凭证不能为空')
    error.code = 'WECHAT_PHONE_CODE_REQUIRED'
    throw error
  }

  const result = await requestWithAccessToken(
    (token) => postPhoneNumberCode(token, phoneCode, fetchImpl),
    fetchImpl
  )
  if (result.errcode || !result.phone_info?.purePhoneNumber) {
    throw wechatError(result, '微信手机号验证失败')
  }
  return result.phone_info
}

export function resetWechatAccessTokenCache() {
  accessTokenCache = null
}

async function postSubscribeMessage(token, payload, fetchImpl) {
  const url = new URL('https://api.weixin.qq.com/cgi-bin/message/subscribe/send')
  url.searchParams.set('access_token', token)
  return requestJson(
    url,
    {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload)
    },
    fetchImpl
  )
}

async function postPhoneNumberCode(token, code, fetchImpl) {
  const url = new URL('https://api.weixin.qq.com/wxa/business/getuserphonenumber')
  url.searchParams.set('access_token', token)
  return requestJson(
    url,
    {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ code })
    },
    fetchImpl
  )
}

async function requestWithAccessToken(request, fetchImpl) {
  let token = await getStableAccessToken(false, fetchImpl)
  let result = await request(token)
  if ([40001, 40014].includes(Number(result.errcode))) {
    accessTokenCache = null
    token = await getStableAccessToken(true, fetchImpl)
    result = await request(token)
  }
  return result
}

async function requestJson(url, options, fetchImpl) {
  if (typeof fetchImpl !== 'function') {
    throw new Error('当前 Node.js 版本不支持 fetch，请使用 Node.js 18 及以上版本')
  }
  const response = await fetchImpl(url, { ...options, signal: AbortSignal.timeout(REQUEST_TIMEOUT_MS) })
  const result = await response.json()
  if (!response.ok) {
    throw wechatError(result, `微信接口请求失败（HTTP ${response.status}）`)
  }
  return result
}

function ensureWechatConfigured() {
  if (!config.wechat.appId || !config.wechat.appSecret) {
    const error = new Error('微信小程序 AppID 或 AppSecret 未配置')
    error.code = 'WECHAT_NOT_CONFIGURED'
    throw error
  }
}

function wechatError(result, fallbackMessage) {
  const error = new Error(result?.errmsg || fallbackMessage)
  error.code = result?.errcode || 'WECHAT_API_ERROR'
  return error
}
