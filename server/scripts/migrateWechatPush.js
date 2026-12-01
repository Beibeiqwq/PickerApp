import { pool, query } from '../src/db.js'

async function columnExists(tableName, columnName) {
  const rows = await query(
    `SELECT COUNT(*) AS count
     FROM information_schema.COLUMNS
     WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = ? AND COLUMN_NAME = ?`,
    [tableName, columnName]
  )
  return Number(rows[0].count) > 0
}

async function indexExists(tableName, indexName) {
  const rows = await query(
    `SELECT COUNT(*) AS count
     FROM information_schema.STATISTICS
     WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = ? AND INDEX_NAME = ?`,
    [tableName, indexName]
  )
  return Number(rows[0].count) > 0
}

async function foreignKeyExists(tableName, constraintName) {
  const rows = await query(
    `SELECT COUNT(*) AS count
     FROM information_schema.TABLE_CONSTRAINTS
     WHERE TABLE_SCHEMA = DATABASE()
       AND TABLE_NAME = ?
       AND CONSTRAINT_NAME = ?
       AND CONSTRAINT_TYPE = 'FOREIGN KEY'`,
    [tableName, constraintName]
  )
  return Number(rows[0].count) > 0
}

async function addColumn(tableName, columnName, definition) {
  if (!(await columnExists(tableName, columnName))) {
    await query(`ALTER TABLE ${tableName} ADD COLUMN ${columnName} ${definition}`)
  }
}

try {
  await addColumn('users', 'wechat_openid', 'VARCHAR(64) NULL AFTER balance_cents')
  if (!(await indexExists('users', 'uk_users_wechat_openid'))) {
    await query(`ALTER TABLE users ADD UNIQUE KEY uk_users_wechat_openid (wechat_openid)`)
  }

  await query(
    `CREATE TABLE IF NOT EXISTS user_wechat_subscriptions (
      user_id CHAR(36) NOT NULL,
      template_id VARCHAR(64) NOT NULL,
      status ENUM('accept', 'reject', 'ban', 'filter') NOT NULL DEFAULT 'reject',
      remaining_count INT UNSIGNED NOT NULL DEFAULT 0,
      updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
      PRIMARY KEY (user_id, template_id),
      CONSTRAINT fk_wechat_subscriptions_user
        FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
    ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
  )

  await query(
    `CREATE TABLE IF NOT EXISTS wechat_callback_events (
      id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
      event_key CHAR(64) NOT NULL,
      user_id CHAR(36) NULL,
      openid VARCHAR(64) NOT NULL DEFAULT '',
      event_type VARCHAR(64) NOT NULL,
      template_id VARCHAR(64) NULL,
      subscription_status VARCHAR(32) NULL,
      message_id VARCHAR(64) NULL,
      error_code VARCHAR(40) NULL,
      error_status VARCHAR(120) NULL,
      payload_json JSON NOT NULL,
      created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
      UNIQUE KEY uk_wechat_callback_event_key (event_key),
      KEY idx_wechat_callback_user_time (user_id, created_at),
      KEY idx_wechat_callback_openid_time (openid, created_at),
      CONSTRAINT fk_wechat_callback_user
        FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE SET NULL
    ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
  )

  await addColumn('vehicle_faults', 'handler_user_id', 'CHAR(36) NULL AFTER status')
  if (!(await indexExists('vehicle_faults', 'idx_vehicle_faults_handler'))) {
    await query(`ALTER TABLE vehicle_faults ADD KEY idx_vehicle_faults_handler (handler_user_id)`)
  }
  if (!(await foreignKeyExists('vehicle_faults', 'fk_vehicle_faults_handler'))) {
    await query(
      `ALTER TABLE vehicle_faults
       ADD CONSTRAINT fk_vehicle_faults_handler
       FOREIGN KEY (handler_user_id) REFERENCES users(id) ON DELETE SET NULL`
    )
  }

  await addColumn(
    'user_messages',
    'wechat_push_status',
    "ENUM('not_requested', 'pending', 'sent', 'skipped', 'failed') NOT NULL DEFAULT 'not_requested' AFTER content"
  )
  await addColumn('user_messages', 'wechat_template_id', 'VARCHAR(64) NULL AFTER wechat_push_status')
  await addColumn('user_messages', 'wechat_push_attempts', 'TINYINT UNSIGNED NOT NULL DEFAULT 0 AFTER wechat_template_id')
  await addColumn('user_messages', 'wechat_push_error_code', 'VARCHAR(40) NULL AFTER wechat_push_attempts')
  await addColumn('user_messages', 'wechat_push_error_message', "VARCHAR(255) NOT NULL DEFAULT '' AFTER wechat_push_error_code")
  await addColumn('user_messages', 'wechat_push_next_attempt_at', 'DATETIME NULL AFTER wechat_push_error_message')
  await addColumn('user_messages', 'wechat_push_sent_at', 'DATETIME NULL AFTER wechat_push_next_attempt_at')
  if (!(await indexExists('user_messages', 'idx_user_messages_wechat_pending'))) {
    await query(
      `ALTER TABLE user_messages
       ADD KEY idx_user_messages_wechat_pending
         (wechat_push_status, wechat_push_next_attempt_at, id)`
    )
  }

  await addColumn(
    'vehicle_notification_states',
    'task_state',
    "ENUM('unknown', 'idle', 'running', 'completed', 'failed') NOT NULL DEFAULT 'unknown' AFTER battery_percent"
  )

  console.log('WeChat push migration completed')
} finally {
  await pool.end()
}
