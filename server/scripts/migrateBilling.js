import { pool, query } from '../src/db.js'
import {
  buildOrderNo,
  formatOrderDate,
  nextOrderNo,
  ORDER_PREFIX,
  transactionOrderPrefix
} from '../src/services/orderService.js'

async function indexExists(tableName, indexName) {
  const rows = await query(
    `SELECT COUNT(*) AS count
     FROM information_schema.STATISTICS
     WHERE TABLE_SCHEMA = DATABASE()
       AND TABLE_NAME = ?
       AND INDEX_NAME = ?`,
    [tableName, indexName]
  )
  return Number(rows[0].count) > 0
}

async function columnExists(tableName, columnName) {
  const rows = await query(
    `SELECT COUNT(*) AS count
     FROM information_schema.COLUMNS
     WHERE TABLE_SCHEMA = DATABASE()
       AND TABLE_NAME = ?
       AND COLUMN_NAME = ?`,
    [tableName, columnName]
  )
  return Number(rows[0].count) > 0
}

await query(
  `DELETE uv FROM user_vehicles uv
   JOIN (
     SELECT vehicle_id, MIN(created_at) AS keep_created_at
     FROM user_vehicles
     GROUP BY vehicle_id
     HAVING COUNT(*) > 1
   ) dup ON dup.vehicle_id = uv.vehicle_id
   WHERE uv.created_at > dup.keep_created_at`
)

await query(
  `DELETE uv FROM user_vehicles uv
   JOIN (
     SELECT vehicle_id, MIN(user_id) AS keep_user_id
     FROM user_vehicles
     GROUP BY vehicle_id
     HAVING COUNT(*) > 1
   ) dup ON dup.vehicle_id = uv.vehicle_id
   WHERE uv.user_id != dup.keep_user_id`
)
if (!(await indexExists('user_vehicles', 'uk_user_vehicles_vehicle'))) {
  await query(`ALTER TABLE user_vehicles ADD UNIQUE KEY uk_user_vehicles_vehicle (vehicle_id)`)
}

if (!(await columnExists('user_vehicles', 'remark'))) {
  await query(`ALTER TABLE user_vehicles ADD COLUMN remark VARCHAR(255) NOT NULL DEFAULT '' AFTER vehicle_id`)
}

if (!(await columnExists('user_vehicles', 'lease_expires_at'))) {
  await query(`ALTER TABLE user_vehicles ADD COLUMN lease_expires_at DATETIME NULL AFTER remark`)
}

if (!(await indexExists('user_vehicles', 'idx_user_vehicles_lease_expires'))) {
  await query(`ALTER TABLE user_vehicles ADD KEY idx_user_vehicles_lease_expires (lease_expires_at)`)
}

await query(`UPDATE vehicle_billing_settings SET mode = 'day' WHERE mode = 'once'`)
await query(`UPDATE vehicle_billing_settings SET mode = 'day' WHERE mode != 'day'`)
await query(
  `ALTER TABLE vehicle_billing_settings
   MODIFY mode ENUM('day', 'month') NOT NULL DEFAULT 'day'`
)

await query(
  `CREATE TABLE IF NOT EXISTS daily_order_sequences (
    order_date DATE PRIMARY KEY,
    last_sequence INT UNSIGNED NOT NULL DEFAULT 0,
    updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

await query(
  `CREATE TABLE IF NOT EXISTS vehicle_billing_records (
    id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
    customer_id CHAR(36) NOT NULL,
    vehicle_id CHAR(36) NOT NULL,
    user_id CHAR(36) NOT NULL,
    mode ENUM('day', 'month') NOT NULL,
    period_key VARCHAR(20) NOT NULL,
    order_no VARCHAR(32) NULL,
    amount_cents INT NOT NULL,
    status ENUM('paid', 'overdue') NOT NULL,
    paid_at DATETIME NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    UNIQUE KEY uk_vehicle_billing_period (vehicle_id, mode, period_key),
    UNIQUE KEY uk_vehicle_billing_order_no (order_no),
    KEY idx_vehicle_billing_user_status (user_id, status, created_at),
    KEY idx_vehicle_billing_customer_status (customer_id, status, created_at),
    CONSTRAINT fk_vehicle_billing_records_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_vehicle_billing_records_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE,
    CONSTRAINT fk_vehicle_billing_records_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

if (!(await columnExists('vehicle_billing_records', 'order_no'))) {
  await query(`ALTER TABLE vehicle_billing_records ADD COLUMN order_no VARCHAR(32) NULL AFTER period_key`)
}

const addedTransactionOrderNo = !(await columnExists('account_transactions', 'order_no'))
if (addedTransactionOrderNo) {
  await query(`ALTER TABLE account_transactions ADD COLUMN order_no VARCHAR(32) NULL AFTER user_id`)
}

if (addedTransactionOrderNo) {
  await rebuildHistoricalOrderNos()
} else {
  await seedDailyOrderSequences()
  await backfillMissingOrderNos()
}

if (!(await indexExists('vehicle_billing_records', 'uk_vehicle_billing_order_no'))) {
  await query(`ALTER TABLE vehicle_billing_records ADD UNIQUE KEY uk_vehicle_billing_order_no (order_no)`)
}

if (!(await indexExists('account_transactions', 'uk_account_transactions_order_no'))) {
  await query(`ALTER TABLE account_transactions ADD UNIQUE KEY uk_account_transactions_order_no (order_no)`)
}

const [summary] = await Promise.all([
  query(`SELECT COUNT(*) AS count FROM vehicle_billing_records`),
  query(`SHOW INDEX FROM user_vehicles WHERE Key_name = 'uk_user_vehicles_vehicle'`)
])
console.log(JSON.stringify({ billingRecords: summary[0].count }, null, 2))
await pool.end()

async function rebuildHistoricalOrderNos() {
  const connection = await pool.getConnection()
  try {
    await connection.beginTransaction()
    const [billingRows] = await connection.execute(
      `SELECT id, customer_id, user_id, vehicle_id, mode, period_key, created_at
       FROM vehicle_billing_records
       ORDER BY created_at ASC, id ASC`
    )
    const [transactionRows] = await connection.execute(
      `SELECT id, customer_id, user_id, type, title, remark, created_at
       FROM account_transactions
       ORDER BY created_at ASC, id ASC`
    )

    const billingByRemark = new Map()
    for (const row of billingRows) {
      billingByRemark.set(transactionBillingKey(row, true), row)
      billingByRemark.set(transactionBillingKey(row, false), row)
    }

    const linkedTransactionByBillingId = new Map()
    const events = billingRows.map((row) => ({ kind: 'billing', row }))
    for (const row of transactionRows) {
      const key = `${row.customer_id}|${row.user_id}|${row.remark}`
      const billing = billingByRemark.get(key)
      if (billing && !linkedTransactionByBillingId.has(String(billing.id))) {
        linkedTransactionByBillingId.set(String(billing.id), row.id)
      } else {
        events.push({ kind: 'transaction', row })
      }
    }

    events.sort((left, right) => {
      const timeDiff = new Date(left.row.created_at).getTime() - new Date(right.row.created_at).getTime()
      if (timeDiff !== 0) return timeDiff
      if (left.kind !== right.kind) return left.kind === 'billing' ? -1 : 1
      return Number(left.row.id) - Number(right.row.id)
    })

    await connection.execute(`DELETE FROM daily_order_sequences`)
    const sequenceByDate = new Map()
    for (const event of events) {
      const dateText = formatOrderDate(event.row.created_at)
      const sequence = (sequenceByDate.get(dateText) || 0) + 1
      sequenceByDate.set(dateText, sequence)
      const prefix = event.kind === 'billing'
        ? ORDER_PREFIX.billing
        : transactionOrderPrefix(event.row)
      const orderNo = buildOrderNo(prefix, event.row.created_at, sequence)

      if (event.kind === 'billing') {
        await connection.execute(
          `UPDATE vehicle_billing_records SET order_no = ? WHERE id = ?`,
          [orderNo, event.row.id]
        )
        const transactionId = linkedTransactionByBillingId.get(String(event.row.id))
        if (transactionId) {
          await connection.execute(
            `UPDATE account_transactions SET order_no = ? WHERE id = ?`,
            [orderNo, transactionId]
          )
        }
      } else {
        await connection.execute(
          `UPDATE account_transactions SET order_no = ? WHERE id = ?`,
          [orderNo, event.row.id]
        )
      }
    }

    for (const [dateText, sequence] of sequenceByDate) {
      await connection.execute(
        `INSERT INTO daily_order_sequences (order_date, last_sequence) VALUES (?, ?)`,
        [toSqlDate(dateText), sequence]
      )
    }
    await connection.commit()
  } catch (error) {
    await connection.rollback()
    throw error
  } finally {
    connection.release()
  }
}

async function seedDailyOrderSequences() {
  await query(
    `INSERT INTO daily_order_sequences (order_date, last_sequence)
     SELECT STR_TO_DATE(SUBSTRING(order_no, 3, 8), '%Y%m%d') AS order_date,
            MAX(CAST(SUBSTRING(order_no, 11) AS UNSIGNED)) AS last_sequence
     FROM (
       SELECT order_no FROM vehicle_billing_records WHERE order_no IS NOT NULL AND order_no != ''
       UNION ALL
       SELECT order_no FROM account_transactions WHERE order_no IS NOT NULL AND order_no != ''
     ) orders
     WHERE order_no REGEXP '^(CZ|KF|YJ|TZ)[0-9]{11,}$'
     GROUP BY SUBSTRING(order_no, 3, 8)
     ON DUPLICATE KEY UPDATE last_sequence = GREATEST(last_sequence, VALUES(last_sequence))`
  )
}

async function backfillMissingOrderNos() {
  const connection = await pool.getConnection()
  try {
    await connection.beginTransaction()
    const [billingRows] = await connection.execute(
      `SELECT id, created_at
       FROM vehicle_billing_records
       WHERE order_no IS NULL OR order_no = ''
       ORDER BY created_at ASC, id ASC
       FOR UPDATE`
    )
    for (const row of billingRows) {
      const orderNo = await nextOrderNo(connection, ORDER_PREFIX.billing, row.created_at)
      await connection.execute(
        `UPDATE vehicle_billing_records SET order_no = ? WHERE id = ?`,
        [orderNo, row.id]
      )
    }

    await connection.execute(
      `UPDATE account_transactions t
       JOIN vehicle_billing_records r
         ON r.customer_id = t.customer_id
        AND r.user_id = t.user_id
        AND (
          t.remark = CONCAT('vehicle ', r.vehicle_id, ' ', r.mode, ' ', r.period_key)
          OR t.remark = CONCAT('vehicle ', r.vehicle_id, ' ', r.period_key)
        )
       SET t.order_no = r.order_no
       WHERE t.order_no IS NULL OR t.order_no = ''`
    )

    const [transactionRows] = await connection.execute(
      `SELECT id, type, title, remark, created_at
       FROM account_transactions
       WHERE order_no IS NULL OR order_no = ''
       ORDER BY created_at ASC, id ASC
       FOR UPDATE`
    )
    for (const row of transactionRows) {
      const orderNo = await nextOrderNo(connection, transactionOrderPrefix(row), row.created_at)
      await connection.execute(
        `UPDATE account_transactions SET order_no = ? WHERE id = ?`,
        [orderNo, row.id]
      )
    }
    await connection.commit()
  } catch (error) {
    await connection.rollback()
    throw error
  } finally {
    connection.release()
  }
}

function transactionBillingKey(row, includeMode) {
  const remark = includeMode
    ? `vehicle ${row.vehicle_id} ${row.mode} ${row.period_key}`
    : `vehicle ${row.vehicle_id} ${row.period_key}`
  return `${row.customer_id}|${row.user_id}|${remark}`
}

function toSqlDate(dateText) {
  return `${dateText.slice(0, 4)}-${dateText.slice(4, 6)}-${dateText.slice(6, 8)}`
}
