import { Router } from 'express'
import { config } from '../config.js'
import { query } from '../db.js'
import { authenticate } from '../middleware/auth.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { code2Session } from '../services/wechatClient.js'
import { listWechatTemplates } from '../services/wechatPushService.js'
import { processWechatCallbackEvent } from '../services/wechatCallbackService.js'
import {
  decryptWechatMessage,
  verifyWechatSignature
} from '../services/wechatMessageCrypto.js'

const router = Router()
const subscriptionStatuses = new Set(['accept', 'reject', 'ban', 'filter'])

router.get('/callback', asyncHandler(async (req, res) => {
  if (!callbackConfigured()) {
    return res.status(503).type('text/plain').send('wechat callback not configured')
  }

  const timestamp = String(req.query.timestamp || '')
  const nonce = String(req.query.nonce || '')
  const echo = String(req.query.echostr || '')
  if (!timestamp || !nonce || !echo) {
    return res.status(400).type('text/plain').send('missing callback parameters')
  }

  const messageSignature = String(req.query.msg_signature || '')
  if (messageSignature) {
    if (!verifyWechatSignature(
      messageSignature,
      config.wechat.messageToken,
      timestamp,
      nonce,
      echo
    )) {
      return res.status(403).type('text/plain').send('invalid signature')
    }
    let plainEcho
    try {
      plainEcho = decryptWechatMessage(
        echo,
        config.wechat.messageAesKey,
        config.wechat.appId
      )
    } catch {
      return res.status(400).type('text/plain').send('invalid encrypted echo')
    }
    return res.type('text/plain').send(plainEcho)
  }

  const signature = String(req.query.signature || '')
  if (!verifyWechatSignature(signature, config.wechat.messageToken, timestamp, nonce)) {
    return res.status(403).type('text/plain').send('invalid signature')
  }
  res.type('text/plain').send(echo)
}))

router.post('/callback', asyncHandler(async (req, res) => {
  if (!callbackConfigured()) {
    return res.status(503).type('text/plain').send('wechat callback not configured')
  }

  const timestamp = String(req.query.timestamp || '')
  const nonce = String(req.query.nonce || '')
  const encrypted = String(req.body?.Encrypt || req.body?.encrypt || '')
  let payload = req.body

  if (encrypted) {
    const signature = String(req.query.msg_signature || '')
    if (!verifyWechatSignature(
      signature,
      config.wechat.messageToken,
      timestamp,
      nonce,
      encrypted
    )) {
      return res.status(403).type('text/plain').send('invalid signature')
    }
    let plaintext
    try {
      plaintext = decryptWechatMessage(
        encrypted,
        config.wechat.messageAesKey,
        config.wechat.appId
      )
    } catch {
      return res.status(400).type('text/plain').send('invalid encrypted message')
    }
    try {
      payload = JSON.parse(plaintext)
    } catch {
      return res.status(400).type('text/plain').send('invalid message payload')
    }
  } else {
    const signature = String(req.query.signature || '')
    if (!verifyWechatSignature(signature, config.wechat.messageToken, timestamp, nonce)) {
      return res.status(403).type('text/plain').send('invalid signature')
    }
  }

  await processWechatCallbackEvent(payload)
  res.type('text/plain').send('success')
}))

router.use(authenticate)

router.post('/bind', asyncHandler(async (req, res) => {
  const code = String(req.body?.code || '').trim()
  if (!code) return res.status(400).json({ message: '微信登录 code 必填' })
  if (!config.wechat.appSecret) {
    return res.status(503).json({ message: '服务端尚未配置微信 AppSecret' })
  }

  const session = await code2Session(code)
  const existing = await query(
    `SELECT id FROM users WHERE wechat_openid = ? AND id != ? LIMIT 1`,
    [session.openid, req.user.id]
  )
  if (existing.length > 0) {
    return res.status(409).json({ message: '该微信账号已绑定其他用户' })
  }

  await query(
    `UPDATE users SET wechat_openid = ? WHERE id = ? AND customer_id = ?`,
    [session.openid, req.user.id, req.user.customer_id]
  )
  res.json({ success: true, bound: true })
}))

router.get('/subscriptions', asyncHandler(async (req, res) => {
  const rows = await query(
    `SELECT template_id, status, remaining_count, updated_at
     FROM user_wechat_subscriptions
     WHERE user_id = ?`,
    [req.user.id]
  )
  const records = new Map(rows.map((row) => [row.template_id, row]))
  const templates = listWechatTemplates().map((template) => {
    const record = records.get(template.id)
    return {
      ...template,
      status: record?.status || '',
      remainingCount: Number(record?.remaining_count || 0),
      updatedAt: record?.updated_at || ''
    }
  })
  res.json({
    bound: Boolean(req.user.wechat_openid),
    configured: Boolean(config.wechat.appId && config.wechat.appSecret),
    templates
  })
}))

router.post('/subscriptions', asyncHandler(async (req, res) => {
  if (!req.user.wechat_openid) {
    return res.status(409).json({ message: '请先绑定微信账号' })
  }

  const results = req.body?.results
  if (!results || typeof results !== 'object' || Array.isArray(results)) {
    return res.status(400).json({ message: '订阅结果格式不正确' })
  }

  const allowedTemplateIds = new Set(listWechatTemplates().map((template) => template.id))
  const entries = Object.entries(results).filter(([templateId, status]) =>
    allowedTemplateIds.has(templateId) && subscriptionStatuses.has(status)
  )
  if (entries.length === 0) {
    return res.status(400).json({ message: '没有有效的订阅结果' })
  }

  for (const [templateId, status] of entries) {
    await query(
      `INSERT INTO user_wechat_subscriptions
         (user_id, template_id, status, remaining_count)
       VALUES (?, ?, ?, ?)
       ON DUPLICATE KEY UPDATE
         status = VALUES(status),
         remaining_count = CASE
           WHEN VALUES(status) = 'accept' THEN remaining_count + 1
           WHEN VALUES(status) = 'ban' THEN 0
           ELSE remaining_count
         END`,
      [req.user.id, templateId, status, status === 'accept' ? 1 : 0]
    )
  }
  res.json({ success: true })
}))

export default router

function callbackConfigured() {
  return Boolean(
    config.wechat.appId &&
    config.wechat.messageToken &&
    config.wechat.messageAesKey
  )
}
