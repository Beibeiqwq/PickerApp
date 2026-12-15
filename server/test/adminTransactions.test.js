import assert from 'node:assert/strict'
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
