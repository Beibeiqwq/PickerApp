import test from 'node:test'
import assert from 'node:assert/strict'
import {
  buildWechatSignature,
  decryptWechatMessage,
  encryptWechatMessage,
  verifyWechatSignature
} from '../src/services/wechatMessageCrypto.js'

const appId = 'wx4b2f097cf33dec86'
const token = 'callback-token-for-test'
const encodingAesKey = Buffer.alloc(32, 7).toString('base64').replace(/=$/, '')

test('safe-mode message encrypts and decrypts with WeChat framing', () => {
  const message = JSON.stringify({ Event: 'subscribe_msg_popup_event', List: { TemplateId: 'template-1' } })
  const encrypted = encryptWechatMessage(message, encodingAesKey, appId, Buffer.alloc(16, 3))
  const signature = buildWechatSignature(token, '1714037059', '486452656', encrypted)

  assert.equal(
    verifyWechatSignature(signature, token, '1714037059', '486452656', encrypted),
    true
  )
  assert.equal(decryptWechatMessage(encrypted, encodingAesKey, appId), message)
})

test('signature and AppID tampering are rejected', () => {
  const encrypted = encryptWechatMessage('echo-value', encodingAesKey, appId, Buffer.alloc(16, 5))
  assert.equal(
    verifyWechatSignature('0'.repeat(40), token, '1', '2', encrypted),
    false
  )
  assert.throws(
    () => decryptWechatMessage(encrypted, encodingAesKey, 'wrong-app-id'),
    /AppID/
  )
})

test('plaintext validation signature uses token, timestamp and nonce', () => {
  const signature = buildWechatSignature(token, '100', '200')
  assert.equal(verifyWechatSignature(signature, token, '100', '200'), true)
  assert.equal(verifyWechatSignature(signature, token, '100', '201'), false)
})
