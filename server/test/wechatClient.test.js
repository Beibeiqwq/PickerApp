import test, { afterEach, beforeEach } from 'node:test'
import assert from 'node:assert/strict'
import { config } from '../src/config.js'
import {
  code2Session,
  getPhoneNumberByCode,
  resetWechatAccessTokenCache,
  sendSubscribeMessage
} from '../src/services/wechatClient.js'

const originalSecret = config.wechat.appSecret

beforeEach(() => {
  config.wechat.appSecret = 'test-secret'
  resetWechatAccessTokenCache()
})

afterEach(() => {
  config.wechat.appSecret = originalSecret
  resetWechatAccessTokenCache()
})

test('code2Session sends the temporary code only to the WeChat server', async () => {
  let requestedUrl = ''
  const result = await code2Session('temporary-code', async (url) => {
    requestedUrl = String(url)
    return jsonResponse({ openid: 'openid-1', session_key: 'session-key' })
  })

  assert.equal(result.openid, 'openid-1')
  assert.match(requestedUrl, /js_code=temporary-code/)
  assert.match(requestedUrl, /secret=test-secret/)
})

test('subscribe send refreshes an invalid stable token once', async () => {
  const calls = []
  const responses = [
    { access_token: 'token-old', expires_in: 7200 },
    { errcode: 40014, errmsg: 'invalid access_token' },
    { access_token: 'token-new', expires_in: 7200 },
    { errcode: 0, errmsg: 'ok' }
  ]
  const result = await sendSubscribeMessage({ touser: 'openid-1' }, async (url, options = {}) => {
    calls.push({ url: String(url), body: options.body || '' })
    return jsonResponse(responses.shift())
  })

  assert.equal(result.errcode, 0)
  assert.equal(calls.length, 4)
  assert.match(calls[1].url, /access_token=token-old/)
  assert.match(calls[2].body, /"force_refresh":true/)
  assert.match(calls[3].url, /access_token=token-new/)
})

test('phone number code is exchanged through the official server API', async () => {
  const calls = []
  const responses = [
    { access_token: 'phone-token', expires_in: 7200 },
    {
      errcode: 0,
      phone_info: {
        phoneNumber: '13800138000',
        purePhoneNumber: '13800138000',
        countryCode: '86'
      }
    }
  ]
  const phoneInfo = await getPhoneNumberByCode('phone-code', async (url, options = {}) => {
    calls.push({ url: String(url), body: options.body || '' })
    return jsonResponse(responses.shift())
  })

  assert.equal(phoneInfo.purePhoneNumber, '13800138000')
  assert.match(calls[1].url, /\/wxa\/business\/getuserphonenumber/)
  assert.match(calls[1].url, /access_token=phone-token/)
  assert.deepEqual(JSON.parse(calls[1].body), { code: 'phone-code' })
})

function jsonResponse(body, status = 200) {
  return {
    ok: status >= 200 && status < 300,
    status,
    json: async () => body
  }
}
