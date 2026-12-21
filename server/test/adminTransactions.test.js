import assert from 'node:assert/strict'
import { readdir, readFile, rm } from 'node:fs/promises'
import { once } from 'node:events'
import test from 'node:test'
import express from 'express'
import { pool } from '../src/db.js'
import { signUserToken } from '../src/middleware/auth.js'
import adminRouter from '../src/routes/admin.js'

test('管理员按用户查看流水时保留客户范围、搜索和分页', async (t) => {
  const admin = { id: 'admin', customer_id: 'customer-1', role: 'admin' }
  const user = { id: 'user-1', customer_id: 'customer-1', role: 'user' }
  const otherAdmin = { id: 'other-admin', customer_id: 'customer-2', role: 'admin' }
  const users = [admin, user, otherAdmin]
  const records = [
    { id: 4, customer_id: 'customer-1', user_id: 'user-2', title: '账户充值' },
    { id: 3, customer_id: 'customer-1', user_id: user.id, title: '欠费补扣' },
    { id: 2, customer_id: 'customer-1', user_id: user.id, title: '账户充值' },
    { id: 1, customer_id: 'customer-2', user_id: 'user-3', title: '账户充值' }
  ]
  t.mock.method(pool, 'execute', async (sql, params) => {
    if (sql.includes('FROM users')) return [users.filter((account) => account.id === params[0])]
    assert.match(sql, /FROM account_transactions t/)
    assert.match(sql, /WHERE t\.customer_id = \?/)
    assert.match(sql, /ORDER BY t\.created_at DESC, t\.id DESC/)

    const filteredByUser = sql.includes('AND t.user_id = ?')
    const filteredByKeyword = sql.includes('AND (\n      t.order_no LIKE ?')
    assert.equal(params.length, 1 + Number(filteredByUser) + (filteredByKeyword ? 7 : 0))
    const rows = records.filter((record) =>
      record.customer_id === params[0] &&
      (!filteredByUser || record.user_id === params[1]) &&
      (!filteredByKeyword || record.title.includes(params.at(-1).slice(1, -1)))
    )
    const [, limit, offset] = sql.match(/LIMIT (\d+) OFFSET (\d+)$/)
    return [rows.slice(Number(offset), Number(offset) + Number(limit))]
  })

  const app = express()
  app.use('/api/admin', adminRouter)
  const server = app.listen(0, '127.0.0.1')
  t.after(() => new Promise((resolve) => server.close(resolve)))
  await once(server, 'listening')
  const url = `http://127.0.0.1:${server.address().port}/api/admin/transactions`

  async function request(query, account = admin, expectedStatus = 200) {
    const response = await fetch(`${url}?${new URLSearchParams(query)}`, {
      headers: { Authorization: `Bearer ${signUserToken(account)}` }
    })
    assert.equal(response.status, expectedStatus)
    return response.json()
  }

  const first = await request({ userId: user.id, limit: 1 })
  assert.deepEqual(first.items.map(({ id }) => id), [3])
  assert.equal(first.page.hasMore, true)
  const second = await request({ userId: user.id, limit: 1, offset: 1 })
  assert.deepEqual(second.items.map(({ id }) => id), [2])
  assert.equal(second.page.hasMore, false)
  assert.deepEqual((await request({ userId: user.id, q: '充值' })).items.map(({ id }) => id), [2])
  assert.deepEqual((await request({ userId: user.id }, otherAdmin)).items, [])
  assert.deepEqual((await request({})).items.map(({ id }) => id), [4, 3, 2])
  await request({ userId: user.id }, user, 403)
})

test('管理员备份和清空流水时保持客户范围，并在清空前生成备份', async (t) => {
  const admin = { id: 'admin', customer_id: 'customer-1', role: 'admin' }
  const user = { id: 'user-1', customer_id: 'customer-1', role: 'user' }
  const otherAdmin = { id: 'other-admin', customer_id: 'customer-2', role: 'admin' }
  const otherUser = { id: 'other-user', customer_id: 'customer-1', role: 'user' }
  const users = [admin, user, otherAdmin, otherUser]
  let records = [
    { id: 4, customer_id: 'customer-1', user_id: 'user-2', order_no: 'R4', type: 'recharge', title: '账户充值', amount_cents: 100, balance_after_cents: 100, remark: '', created_at: '2026-12-21 10:04:00' },
    { id: 3, customer_id: 'customer-1', user_id: user.id, order_no: 'D3', type: 'deduct', title: '欠费补扣', amount_cents: -20, balance_after_cents: 80, remark: '', created_at: '2026-12-21 10:03:00' },
    { id: 2, customer_id: 'customer-1', user_id: user.id, order_no: 'R2', type: 'recharge', title: '账户充值', amount_cents: 100, balance_after_cents: 100, remark: '', created_at: '2026-12-21 10:02:00' },
    { id: 1, customer_id: 'customer-2', user_id: 'user-3', order_no: 'R1', type: 'recharge', title: '账户充值', amount_cents: 100, balance_after_cents: 100, remark: '', created_at: '2026-12-21 10:01:00' }
  ]
  const calls = []
  const backupDir = new URL('../uploads/transaction-backups/', import.meta.url)
  const existing = new Set(await readdir(backupDir).catch(() => []))
  t.after(async () => {
    const created = (await readdir(backupDir).catch(() => [])).filter((fileName) => !existing.has(fileName))
    await Promise.all(created.map((fileName) => rm(new URL(fileName, backupDir), { force: true })))
  })

  const execute = async (sql, params = []) => {
    if (sql.includes('FROM users')) return [users.filter((account) => account.id === params[0])]
    if (sql.includes('SELECT t.id, t.customer_id')) {
      const scoped = records.filter((record) => record.customer_id === params[0] && (!params[1] || record.user_id === params[1]))
      return [scoped.map((record) => ({ ...record, username: record.user_id, display_name: record.user_id }))]
    }
    if (sql.includes('DELETE FROM account_transactions')) {
      calls.push(sql)
      const before = records.length
      records = records.filter((record) => record.customer_id !== params[0] || (params[1] && record.user_id !== params[1]))
      return [{ affectedRows: before - records.length }]
    }
    throw new Error('Unexpected query: ' + sql)
  }
  t.mock.method(pool, 'execute', execute)
  t.mock.method(pool, 'getConnection', async () => ({
    execute, beginTransaction: async () => {}, commit: async () => {}, rollback: async () => {}, release() {}
  }))

  const app = express()
  app.use(express.json())
  app.use('/api/admin', adminRouter)
  app.use((error, req, res, next) => res.status(error.statusCode || 500).json({ message: error.message }))
  const server = app.listen(0, '127.0.0.1')
  t.after(() => new Promise((resolve) => server.close(resolve)))
  await once(server, 'listening')
  const origin = `http://127.0.0.1:${server.address().port}`

  async function request(method, path, account, expectedStatus, body) {
    const response = await fetch(origin + path, {
      method,
      headers: { Authorization: `Bearer ${signUserToken(account)}`, 'Content-Type': 'application/json' },
      body: body ? JSON.stringify(body) : undefined
    })
    const result = await response.json()
    assert.equal(response.status, expectedStatus, JSON.stringify(result))
    return result
  }

  const manual = await request('POST', '/api/admin/transactions/backup', admin, 201)
  assert.equal(manual.backup.recordCount, 3)
  const manualPayload = JSON.parse(await readFile(new URL(manual.backup.fileName, backupDir), 'utf8'))
  assert.equal(manualPayload.recordCount, 3)
  assert.equal(manualPayload.records[0].customer_id, admin.customer_id)

  const clearedUser = await request('DELETE', '/api/admin/transactions', admin, 200, { userId: user.id })
  assert.equal(clearedUser.deletedCount, 2)
  assert.equal(clearedUser.backup.recordCount, 2)
  assert.equal(calls.length, 1)
  assert.deepEqual(records.map(({ id }) => id), [4, 1])

  const clearedCustomer = await request('DELETE', '/api/admin/transactions', admin, 200)
  assert.equal(clearedCustomer.deletedCount, 1)
  assert.equal(clearedCustomer.backup.recordCount, 1)
  assert.deepEqual(records.map(({ id }) => id), [1])
  await request('DELETE', '/api/admin/transactions', otherUser, 403)
})
