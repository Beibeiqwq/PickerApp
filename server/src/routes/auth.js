import { Router } from 'express'
import { authenticate, signUserToken } from '../middleware/auth.js'
import { query, withTransaction } from '../db.js'
import { newId } from '../utils/ids.js'
import { createPasswordHash, verifyPassword } from '../utils/password.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { httpError } from '../utils/httpError.js'
import { isFeatureEnabled, loadDefaultCustomerId } from '../services/featureService.js'
import { getPhoneNumberByCode } from '../services/wechatClient.js'

const router = Router()
const phonePattern = /^\d{11}$/

function toClientUser(user) {
  return {
    id: user.id,
    customerId: user.customer_id,
    username: user.username,
    role: user.role,
    displayName: user.display_name || user.username
  }
}

router.post('/login', asyncHandler(async (req, res) => {
  const account = String(req.body?.phone || req.body?.username || '').trim()
  const password = String(req.body?.password || '')
  if (!account || !password) {
    return res.status(400).json({ message: '请输入手机号和密码' })
  }

  const rows = await query(
    `SELECT id, customer_id, username, password_hash, role, display_name, status
     FROM users
     WHERE username = ? OR phone = ?
     LIMIT 1`,
    [account, account]
  )

  const user = rows[0]
  if (!user || user.status !== 'active' || !verifyPassword(password, user.password_hash)) {
    return res.status(401).json({ message: '手机号或密码错误' })
  }

  res.json({
    token: signUserToken(user),
    user: toClientUser(user)
  })
}))

router.post('/wechat-phone-login', asyncHandler(async (req, res) => {
  const code = String(req.body?.code || '').trim()
  if (!code) {
    return res.status(400).json({ message: '微信手机号验证凭证必填' })
  }

  let phoneInfo
  try {
    phoneInfo = await getPhoneNumberByCode(code)
  } catch (error) {
    const errorCode = String(error.code || '')
    if (errorCode === 'WECHAT_NOT_CONFIGURED') {
      return res.status(503).json({ message: '服务端尚未配置微信手机号验证' })
    }
    if (['40029', '40163', 'WECHAT_PHONE_CODE_REQUIRED'].includes(errorCode)) {
      return res.status(400).json({ message: '手机号验证凭证无效或已过期，请重试' })
    }
    return res.status(502).json({ message: '微信手机号验证暂时不可用，请稍后重试' })
  }

  const phone = String(phoneInfo.purePhoneNumber || '').trim()
  if (!phonePattern.test(phone)) {
    return res.status(400).json({ message: '当前手机号格式暂不支持，请使用密码登录' })
  }

  const rows = await query(
    `SELECT id, customer_id, username, role, display_name, status
     FROM users
     WHERE phone = ? OR username = ?
     LIMIT 1`,
    [phone, phone]
  )
  const user = rows[0]
  if (!user) {
    return res.status(404).json({ message: '该手机号尚未注册，请先注册账户' })
  }
  if (user.status !== 'active') {
    return res.status(403).json({ message: '账号已停用，请联系管理员' })
  }

  res.json({
    token: signUserToken(user),
    user: toClientUser(user)
  })
}))

router.get('/registration-status', asyncHandler(async (req, res) => {
  const customerId = await loadDefaultCustomerId()
  res.set('Cache-Control', 'no-store').json({ enabled: await isFeatureEnabled(customerId, 'publicRegistration') })
}))

router.post('/register', asyncHandler(async (req, res) => {
  const phone = String(req.body?.phone || '').trim()
  const password = String(req.body?.password || '')
  const displayName = String(req.body?.displayName || '').trim()
  const email = String(req.body?.email || '').trim()
  if (!phone || !password || !displayName) {
    return res.status(400).json({ message: '手机号、昵称和密码必填' })
  }
  if (!phonePattern.test(phone)) {
    return res.status(400).json({ message: '手机号必须为11位数字' })
  }

  const user = await withTransaction(async (connection) => {
    const execute = async (sql, params) => (await connection.execute(sql, params))[0]
    let customerId = await loadDefaultCustomerId(execute)
    if (!await isFeatureEnabled(customerId, 'publicRegistration', execute)) {
      throw httpError(403, '公开注册已关闭，请联系管理员开户')
    }

    const existing = await execute(
      'SELECT id FROM users WHERE username = ? OR phone = ? LIMIT 1',
      [phone, phone]
    )
    if (existing.length > 0) throw httpError(409, '手机号已注册')

    if (!customerId) {
      customerId = newId()
      await execute('INSERT INTO customers (id, name) VALUES (?, ?)', [customerId, '默认客户'])
    }
    const userId = newId()
    const clientUser = {
      id: userId,
      customer_id: customerId,
      username: phone,
      role: 'user',
      display_name: displayName
    }

    await connection.execute(
      `INSERT INTO users (id, customer_id, username, password_hash, role, display_name, phone, email)
       VALUES (?, ?, ?, ?, 'user', ?, ?, ?)`,
      [userId, customerId, phone, createPasswordHash(password), clientUser.display_name, phone, email]
    )

    return clientUser
  })

  res.status(201).json({
    token: signUserToken(user),
    user: toClientUser(user)
  })
}))

router.get('/me', authenticate, (req, res) => {
  res.json({ user: toClientUser(req.user) })
})

router.post('/logout', authenticate, (req, res) => {
  res.json({ success: true })
})

export default router
