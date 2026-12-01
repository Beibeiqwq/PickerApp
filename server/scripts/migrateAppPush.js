import { pool, query } from '../src/db.js'

const columns = {
  app_push_status: "ENUM('not_requested', 'pending', 'sent', 'skipped', 'failed') NOT NULL DEFAULT 'not_requested'",
  app_push_attempts: "TINYINT UNSIGNED NOT NULL DEFAULT 0",
  app_push_error_message: "VARCHAR(255) NOT NULL DEFAULT ''",
  app_push_next_attempt_at: "DATETIME NULL",
  app_push_sent_at: "DATETIME NULL",
}

try {
  await query(`CREATE TABLE IF NOT EXISTS user_push_devices (
  id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
  user_id CHAR(36) NOT NULL,
  client_id VARCHAR(128) COLLATE utf8mb4_bin NOT NULL,
  platform ENUM('android', 'ios') NOT NULL DEFAULT 'android',
  device_brand VARCHAR(64) NOT NULL DEFAULT '',
  device_model VARCHAR(64) NOT NULL DEFAULT '',
  os_version VARCHAR(64) NOT NULL DEFAULT '',
  enabled TINYINT(1) NOT NULL DEFAULT 1,
  enabled_since TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  last_active_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  UNIQUE KEY uk_push_devices_client_id (client_id),
  KEY idx_push_devices_user (user_id, enabled),
  CONSTRAINT fk_push_devices_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`)

  const existing = await query(
    `SELECT COLUMN_NAME FROM information_schema.COLUMNS
     WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'user_messages'`
  )
  const names = new Set(existing.map((column) => column.COLUMN_NAME))
  for (const [name, definition] of Object.entries(columns)) {
    if (!names.has(name)) await query(`ALTER TABLE user_messages ADD COLUMN ${name} ${definition}`)
  }

  const index = await query(
    `SELECT 1 FROM information_schema.STATISTICS
     WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'user_messages'
       AND INDEX_NAME = 'idx_user_messages_app_pending'
     LIMIT 1`
  )
  if (!index.length) {
    await query(
      `ALTER TABLE user_messages ADD KEY idx_user_messages_app_pending
       (app_push_status, app_push_next_attempt_at, id)`
    )
  }

  // 只将迁移后新写入的站内消息交给 App 推送。
  await query("ALTER TABLE user_messages ALTER COLUMN app_push_status SET DEFAULT 'pending'")
  console.log('App push migration completed')
} finally {
  await pool.end()
}
