import { pool } from '../src/db.js'
import { newId } from '../src/utils/ids.js'
import { createPasswordHash } from '../src/utils/password.js'

const customerName = process.env.ADMIN_CUSTOMER_NAME || '默认客户'
const username = process.env.ADMIN_USERNAME
const password = process.env.ADMIN_PASSWORD
const displayName = process.env.ADMIN_DISPLAY_NAME || '管理员'

if (!username || !password) {
  console.error('请设置 ADMIN_USERNAME 和 ADMIN_PASSWORD')
  process.exit(1)
}

const connection = await pool.getConnection()

try {
  await connection.beginTransaction()

  const customerId = newId()
  await connection.execute(
    `INSERT INTO customers (id, name) VALUES (?, ?)`,
    [customerId, customerName]
  )

  await connection.execute(
    `INSERT INTO users (id, customer_id, username, password_hash, role, display_name)
     VALUES (?, ?, ?, ?, 'admin', ?)`,
    [newId(), customerId, username, createPasswordHash(password), displayName]
  )

  await connection.commit()
  console.log(`已创建客户 ${customerName} 和管理员 ${username}`)
} catch (error) {
  await connection.rollback()
  console.error(error)
  process.exitCode = 1
} finally {
  connection.release()
  await pool.end()
}
