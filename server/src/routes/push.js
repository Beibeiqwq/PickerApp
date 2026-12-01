import { Router } from 'express'
import { config } from '../config.js'
import { query } from '../db.js'
import { authenticate } from '../middleware/auth.js'
import { asyncHandler } from '../utils/asyncHandler.js'

const router = Router()
router.use(authenticate)

router.post('/register-device', asyncHandler(async (req, res) => {
  const body = req.body || {}
  const clientId = parseClientId(body.clientId)
  const { platform } = body
  if (!clientId || !['android', 'ios'].includes(platform)) {
    return res.status(400).json({ message: '无效的推送设备 ID 或平台' })
  }

  await query(
    `INSERT INTO user_push_devices
       (user_id, client_id, platform, device_brand, device_model, os_version)
     VALUES (?, ?, ?, ?, ?, ?)
     ON DUPLICATE KEY UPDATE
       enabled_since = IF(user_id <> VALUES(user_id) OR enabled = 0, NOW(), enabled_since),
       user_id = VALUES(user_id), platform = VALUES(platform),
       device_brand = VALUES(device_brand), device_model = VALUES(device_model),
       os_version = VALUES(os_version), enabled = 1, last_active_at = NOW()`,
    [
      req.user.id,
      clientId,
      platform,
      deviceLabel(body.deviceBrand),
      deviceLabel(body.deviceModel),
      deviceLabel(body.osVersion)
    ]
  )
  return res.json({ bound: true, clientId, platform })
}))

router.post('/unregister-device', asyncHandler(async (req, res) => {
  const clientId = parseClientId(req.body?.clientId)
  if (!clientId) return res.status(400).json({ message: '无效的推送设备 ID' })

  await query(
    'UPDATE user_push_devices SET enabled = 0 WHERE user_id = ? AND client_id = ?',
    [req.user.id, clientId]
  )
  return res.json({ bound: false })
}))

router.get('/status', asyncHandler(async (req, res) => {
  const rows = await query(
    `SELECT client_id, platform, device_brand, device_model, os_version, enabled, last_active_at
     FROM user_push_devices WHERE user_id = ? ORDER BY last_active_at DESC`,
    [req.user.id]
  )
  return res.json({
    configured: Boolean(config.appPush.webhookUrl),
    devices: rows.map((row) => ({
      clientId: row.client_id,
      platform: row.platform,
      deviceBrand: row.device_brand,
      deviceModel: row.device_model,
      osVersion: row.os_version,
      enabled: Boolean(row.enabled),
      lastActiveAt: row.last_active_at
    }))
  })
}))

function parseClientId(value) {
  const clientId = typeof value === 'string' ? value.trim() : ''
  return clientId.length > 0 && clientId.length <= 128 ? clientId : ''
}

function deviceLabel(value) {
  return typeof value === 'string' ? Array.from(value.trim()).slice(0, 64).join('') : ''
}

export default router
