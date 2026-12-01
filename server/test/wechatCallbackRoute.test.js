import test, { after, before } from 'node:test'
import assert from 'node:assert/strict'
import express from 'express'
import { config } from '../src/config.js'
import { pool } from '../src/db.js'
import wechatRouter from '../src/routes/wechat.js'
import {
  buildWechatSignature,
  encryptWechatMessage
} from '../src/services/wechatMessageCrypto.js'

const originalToken = config.wechat.messageToken
const originalAesKey = config.wechat.messageAesKey
const testToken = 'route-callback-token'
const testAesKey = Buffer.alloc(32, 9).toString('base64').replace(/=$/, '')
let server
let baseUrl

before(async () => {
  config.wechat.messageToken = testToken
  config.wechat.messageAesKey = testAesKey
  const app = express()
  app.use(express.json())
  app.use('/api/wechat', wechatRouter)
  server = await new Promise((resolve) => {
    const listener = app.listen(0, '127.0.0.1', () => resolve(listener))
  })
  baseUrl = `http://127.0.0.1:${server.address().port}`
})

after(async () => {
  config.wechat.messageToken = originalToken
  config.wechat.messageAesKey = originalAesKey
  await new Promise((resolve) => server.close(resolve))
  await pool.end()
})

test('public callback GET decrypts and returns the safe-mode echo', async () => {
  const timestamp = '1714037059'
  const nonce = '486452656'
  const echo = encryptWechatMessage('verified-echo', testAesKey, config.wechat.appId, Buffer.alloc(16, 2))
  const signature = buildWechatSignature(testToken, timestamp, nonce, echo)
  const url = new URL('/api/wechat/callback', baseUrl)
  url.searchParams.set('timestamp', timestamp)
  url.searchParams.set('nonce', nonce)
  url.searchParams.set('echostr', echo)
  url.searchParams.set('encrypt_type', 'aes')
  url.searchParams.set('msg_signature', signature)

  const response = await fetch(url)
  assert.equal(response.status, 200)
  assert.equal(await response.text(), 'verified-echo')
})

test('public callback GET rejects an invalid signature before JWT authentication', async () => {
  const url = new URL('/api/wechat/callback', baseUrl)
  url.searchParams.set('timestamp', '1')
  url.searchParams.set('nonce', '2')
  url.searchParams.set('echostr', 'invalid')
  url.searchParams.set('msg_signature', '0'.repeat(40))

  const response = await fetch(url)
  assert.equal(response.status, 403)
  assert.equal(await response.text(), 'invalid signature')
})

test('public callback GET rejects malformed ciphertext after signature validation', async () => {
  const timestamp = '10'
  const nonce = '20'
  const echo = Buffer.alloc(16, 1).toString('base64')
  const signature = buildWechatSignature(testToken, timestamp, nonce, echo)
  const url = new URL('/api/wechat/callback', baseUrl)
  url.searchParams.set('timestamp', timestamp)
  url.searchParams.set('nonce', nonce)
  url.searchParams.set('echostr', echo)
  url.searchParams.set('msg_signature', signature)

  const response = await fetch(url)
  assert.equal(response.status, 400)
  assert.equal(await response.text(), 'invalid encrypted echo')
})
