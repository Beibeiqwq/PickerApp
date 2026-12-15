import { Router } from 'express'
import { authenticate } from '../middleware/auth.js'
import { query, withTransaction } from '../db.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { httpError } from '../utils/httpError.js'
import { newId } from '../utils/ids.js'
import depositRouter from './deposits.js'
import faultRouter from './faults.js'
import henhouseRouter from './henhouses.js'
import messageRouter from './messages.js'

const router = Router()

router.post(['/password-reset/code', '/password-reset/confirm'], (req, res) => {
  res.status(403).json({ message: '找回密码功能已停用，请联系管理员' })
})

router.use(authenticate)
router.use(henhouseRouter, messageRouter, depositRouter, faultRouter)

router.get('/settings', asyncHandler(async (req, res) => {
  const settings = await loadUserSettings(req.user)
  res.json({ data: settings })
}))

router.put('/settings', asyncHandler(async (req, res) => {
  const notificationsEnabled = req.body?.notificationsEnabled !== false
  const privacyModeEnabled = req.body?.privacyModeEnabled === true
  const language = ['zh-CN', 'en-US'].includes(req.body?.language) ? req.body.language : 'zh-CN'
  const theme = ['light', 'dark'].includes(req.body?.theme) ? req.body.theme : 'light'

  await query(
    `INSERT INTO user_settings
       (user_id, customer_id, notifications_enabled, privacy_mode_enabled, language, theme)
     VALUES (?, ?, ?, ?, ?, ?)
     ON DUPLICATE KEY UPDATE
       notifications_enabled = VALUES(notifications_enabled),
       privacy_mode_enabled = VALUES(privacy_mode_enabled),
       language = VALUES(language),
       theme = VALUES(theme)`,
    [req.user.id, req.user.customer_id, notificationsEnabled ? 1 : 0, privacyModeEnabled ? 1 : 0, language, theme]
  )

  res.json({ success: true })
}))

router.get('/addresses', asyncHandler(async (req, res) => {
  const rows = await query(
    `SELECT id, contact_name, phone, province, city, district, detail, is_default, created_at, updated_at
     FROM user_addresses
     WHERE user_id = ? AND customer_id = ?
     ORDER BY is_default DESC, created_at DESC`,
    [req.user.id, req.user.customer_id]
  )
  res.json({ items: rows.map(toClientAddress) })
}))

router.post('/addresses', asyncHandler(async (req, res) => {
  const payload = normalizeAddressPayload(req.body)
  if (!payload.contactName || !payload.phone || !payload.detail) {
    return res.status(400).json({ message: '联系人、手机号和详细地址必填' })
  }

  const id = newId()
  await withTransaction(async (connection) => {
    if (payload.isDefault) {
      await connection.execute(
        `UPDATE user_addresses SET is_default = 0 WHERE user_id = ? AND customer_id = ?`,
        [req.user.id, req.user.customer_id]
      )
    }
    await connection.execute(
      `INSERT INTO user_addresses
       (id, customer_id, user_id, contact_name, phone, province, city, district, detail, is_default)
       VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`,
      [
        id,
        req.user.customer_id,
        req.user.id,
        payload.contactName,
        payload.phone,
        payload.province,
        payload.city,
        payload.district,
        payload.detail,
        payload.isDefault ? 1 : 0
      ]
    )
  })
  res.status(201).json({ id })
}))

router.put('/addresses/:id', asyncHandler(async (req, res) => {
  const payload = normalizeAddressPayload(req.body)
  if (!payload.contactName || !payload.phone || !payload.detail) {
    return res.status(400).json({ message: '联系人、手机号和详细地址必填' })
  }

  await withTransaction(async (connection) => {
    if (payload.isDefault) {
      await connection.execute(
        `UPDATE user_addresses SET is_default = 0 WHERE user_id = ? AND customer_id = ?`,
        [req.user.id, req.user.customer_id]
      )
    }
    const [result] = await connection.execute(
      `UPDATE user_addresses
       SET contact_name = ?, phone = ?, province = ?, city = ?, district = ?, detail = ?, is_default = ?
       WHERE id = ? AND user_id = ? AND customer_id = ?`,
      [
        payload.contactName,
        payload.phone,
        payload.province,
        payload.city,
        payload.district,
        payload.detail,
        payload.isDefault ? 1 : 0,
        req.params.id,
        req.user.id,
        req.user.customer_id
      ]
    )
    if (result.affectedRows === 0) throw httpError(404, '地址不存在')
  })
  res.json({ success: true })
}))

router.delete('/addresses/:id', asyncHandler(async (req, res) => {
  const result = await query(
    `DELETE FROM user_addresses WHERE id = ? AND user_id = ? AND customer_id = ?`,
    [req.params.id, req.user.id, req.user.customer_id]
  )
  if (result.affectedRows === 0) return res.status(404).json({ message: '地址不存在' })
  res.json({ success: true })
}))

async function loadUserSettings(user) {
  const rows = await query(
    `SELECT notifications_enabled, privacy_mode_enabled, language, theme, updated_at
     FROM user_settings
     WHERE user_id = ? AND customer_id = ?
     LIMIT 1`,
    [user.id, user.customer_id]
  )
  const row = rows[0]
  if (!row) {
    return {
      notificationsEnabled: true,
      privacyModeEnabled: false,
      language: 'zh-CN',
      theme: 'light',
      updatedAt: ''
    }
  }
  return {
    notificationsEnabled: Boolean(row.notifications_enabled),
    privacyModeEnabled: Boolean(row.privacy_mode_enabled),
    language: row.language,
    theme: row.theme,
    updatedAt: row.updated_at
  }
}

function normalizeAddressPayload(data = {}) {
  return {
    contactName: String(data.contactName || '').trim(),
    phone: String(data.phone || '').trim(),
    province: String(data.province || '').trim(),
    city: String(data.city || '').trim(),
    district: String(data.district || '').trim(),
    detail: String(data.detail || '').trim(),
    isDefault: data.isDefault === true
  }
}

function toClientAddress(row) {
  return {
    id: row.id,
    contactName: row.contact_name,
    phone: row.phone,
    province: row.province || '',
    city: row.city || '',
    district: row.district || '',
    detail: row.detail || '',
    isDefault: Boolean(row.is_default),
    createdAt: row.created_at,
    updatedAt: row.updated_at
  }
}

export default router
