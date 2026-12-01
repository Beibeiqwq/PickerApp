import { pool, query } from '../src/db.js'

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

async function columnAllowsNull(tableName, columnName) {
  const rows = await query(
    `SELECT IS_NULLABLE
     FROM information_schema.COLUMNS
     WHERE TABLE_SCHEMA = DATABASE()
       AND TABLE_NAME = ?
       AND COLUMN_NAME = ?
     LIMIT 1`,
    [tableName, columnName]
  )
  return rows[0]?.IS_NULLABLE === 'YES'
}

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

if (!(await columnExists('users', 'avatar_url'))) {
  await query(`ALTER TABLE users ADD COLUMN avatar_url VARCHAR(255) NOT NULL DEFAULT '' AFTER email`)
}

if (!(await columnExists('users', 'balance_cents'))) {
  await query(`ALTER TABLE users ADD COLUMN balance_cents INT NOT NULL DEFAULT 0 AFTER avatar_url`)
}

await query(
  `CREATE TABLE IF NOT EXISTS account_transactions (
    id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
    customer_id CHAR(36) NOT NULL,
    user_id CHAR(36) NOT NULL,
    order_no VARCHAR(32) NULL,
    type ENUM('recharge', 'deduct', 'adjust') NOT NULL,
    title VARCHAR(120) NOT NULL,
    amount_cents INT NOT NULL,
    balance_after_cents INT NOT NULL DEFAULT 0,
    remark VARCHAR(255) NOT NULL DEFAULT '',
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE KEY uk_account_transactions_order_no (order_no),
    KEY idx_account_transactions_user_time (user_id, created_at),
    KEY idx_account_transactions_customer_time (customer_id, created_at),
    CONSTRAINT fk_account_transactions_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_account_transactions_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

await query(
  `CREATE TABLE IF NOT EXISTS henhouses (
    id CHAR(36) PRIMARY KEY,
    customer_id CHAR(36) NOT NULL,
    user_id CHAR(36) NOT NULL,
    name VARCHAR(120) NOT NULL,
    location VARCHAR(255) NOT NULL DEFAULT '',
    image_url VARCHAR(255) NOT NULL DEFAULT '',
    robot_count INT NOT NULL DEFAULT 0,
    remark VARCHAR(255) NOT NULL DEFAULT '',
    status ENUM('active', 'disabled') NOT NULL DEFAULT 'active',
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    KEY idx_henhouses_customer (customer_id),
    KEY idx_henhouses_user (user_id),
    CONSTRAINT fk_henhouses_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_henhouses_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

if (!(await columnExists('henhouses', 'user_id'))) {
  if (await columnExists('vehicles', 'henhouse_id')) {
    await query(`UPDATE vehicles SET henhouse_id = NULL WHERE henhouse_id IS NOT NULL`)
  }
  await query(`DELETE FROM henhouses`)
  await query(`ALTER TABLE henhouses ADD COLUMN user_id CHAR(36) NOT NULL AFTER customer_id`)
}

if (!(await indexExists('henhouses', 'idx_henhouses_user'))) {
  await query(`ALTER TABLE henhouses ADD KEY idx_henhouses_user (user_id)`)
}

if (!(await foreignKeyExists('henhouses', 'fk_henhouses_user'))) {
  await query(
    `ALTER TABLE henhouses
     ADD CONSTRAINT fk_henhouses_user
     FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE`
  )
}

if (!(await columnExists('vehicles', 'henhouse_id'))) {
  await query(`ALTER TABLE vehicles ADD COLUMN henhouse_id CHAR(36) NULL AFTER customer_id`)
}

if (!(await indexExists('vehicles', 'idx_vehicles_henhouse'))) {
  await query(`ALTER TABLE vehicles ADD KEY idx_vehicles_henhouse (henhouse_id)`)
}

if (!(await foreignKeyExists('vehicles', 'fk_vehicles_henhouse'))) {
  await query(
    `ALTER TABLE vehicles
     ADD CONSTRAINT fk_vehicles_henhouse
     FOREIGN KEY (henhouse_id) REFERENCES henhouses(id) ON DELETE SET NULL`
  )
}

await query(
  `CREATE TABLE IF NOT EXISTS user_messages (
    id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
    customer_id CHAR(36) NOT NULL,
    user_id CHAR(36) NOT NULL,
    vehicle_id CHAR(36) NULL,
    message_type ENUM('vehicle_alert', 'announcement', 'support_request', 'deposit_refund_request', 'automatic') NOT NULL DEFAULT 'vehicle_alert',
    fault_id BIGINT UNSIGNED NULL,
    sender_user_id CHAR(36) NULL,
    event_type VARCHAR(40) NULL,
    event_key VARCHAR(160) NULL,
    level ENUM('info', 'warn', 'danger') NOT NULL DEFAULT 'info',
    title VARCHAR(120) NOT NULL,
    content VARCHAR(500) NOT NULL DEFAULT '',
    read_at DATETIME NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE KEY uk_user_messages_support_delivery (message_type, fault_id, sender_user_id, user_id),
    UNIQUE KEY uk_user_messages_auto_delivery (event_type, event_key, user_id),
    KEY idx_user_messages_user_time (user_id, created_at),
    KEY idx_user_messages_customer_time (customer_id, created_at),
    KEY idx_user_messages_fault (fault_id),
    KEY idx_user_messages_sender (sender_user_id),
    CONSTRAINT fk_user_messages_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_user_messages_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,
    CONSTRAINT fk_user_messages_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE SET NULL,
    CONSTRAINT fk_user_messages_sender FOREIGN KEY (sender_user_id) REFERENCES users(id) ON DELETE SET NULL
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

await query(`DELETE FROM user_messages WHERE user_id IS NULL`)
if (await columnAllowsNull('user_messages', 'user_id')) {
  await query(`ALTER TABLE user_messages MODIFY user_id CHAR(36) NOT NULL`)
}
if (!(await columnExists('user_messages', 'message_type'))) {
  await query(
    `ALTER TABLE user_messages
     ADD COLUMN message_type ENUM('vehicle_alert', 'announcement', 'support_request', 'deposit_refund_request', 'automatic')
     NOT NULL DEFAULT 'vehicle_alert' AFTER vehicle_id`
  )
} else {
  await query(
    `ALTER TABLE user_messages
     MODIFY message_type ENUM('vehicle_alert', 'announcement', 'support_request', 'deposit_refund_request', 'automatic')
     NOT NULL DEFAULT 'vehicle_alert'`
  )
}
if (!(await columnExists('user_messages', 'fault_id'))) {
  await query(`ALTER TABLE user_messages ADD COLUMN fault_id BIGINT UNSIGNED NULL AFTER message_type`)
}
if (!(await columnExists('user_messages', 'sender_user_id'))) {
  await query(`ALTER TABLE user_messages ADD COLUMN sender_user_id CHAR(36) NULL AFTER fault_id`)
}
if (!(await columnExists('user_messages', 'event_type'))) {
  await query(`ALTER TABLE user_messages ADD COLUMN event_type VARCHAR(40) NULL AFTER sender_user_id`)
}
if (!(await columnExists('user_messages', 'event_key'))) {
  await query(`ALTER TABLE user_messages ADD COLUMN event_key VARCHAR(160) NULL AFTER event_type`)
}
if (!(await indexExists('user_messages', 'uk_user_messages_support_delivery'))) {
  await query(
    `ALTER TABLE user_messages
     ADD UNIQUE KEY uk_user_messages_support_delivery (message_type, fault_id, sender_user_id, user_id)`
  )
}
if (!(await indexExists('user_messages', 'uk_user_messages_auto_delivery'))) {
  await query(
    `ALTER TABLE user_messages
     ADD UNIQUE KEY uk_user_messages_auto_delivery (event_type, event_key, user_id)`
  )
}
if (!(await indexExists('user_messages', 'idx_user_messages_fault'))) {
  await query(`ALTER TABLE user_messages ADD KEY idx_user_messages_fault (fault_id)`)
}
if (!(await indexExists('user_messages', 'idx_user_messages_sender'))) {
  await query(`ALTER TABLE user_messages ADD KEY idx_user_messages_sender (sender_user_id)`)
}
if (!(await foreignKeyExists('user_messages', 'fk_user_messages_sender'))) {
  await query(
    `ALTER TABLE user_messages
     ADD CONSTRAINT fk_user_messages_sender
     FOREIGN KEY (sender_user_id) REFERENCES users(id) ON DELETE SET NULL`
  )
}

await query(
  `CREATE TABLE IF NOT EXISTS user_settings (
    user_id CHAR(36) PRIMARY KEY,
    customer_id CHAR(36) NOT NULL,
    notifications_enabled TINYINT(1) NOT NULL DEFAULT 1,
    privacy_mode_enabled TINYINT(1) NOT NULL DEFAULT 0,
    language VARCHAR(20) NOT NULL DEFAULT 'zh-CN',
    theme VARCHAR(20) NOT NULL DEFAULT 'light',
    updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    CONSTRAINT fk_user_settings_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_user_settings_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

await query(
  `CREATE TABLE IF NOT EXISTS user_addresses (
    id CHAR(36) PRIMARY KEY,
    customer_id CHAR(36) NOT NULL,
    user_id CHAR(36) NOT NULL,
    contact_name VARCHAR(80) NOT NULL,
    phone VARCHAR(40) NOT NULL,
    province VARCHAR(80) NOT NULL DEFAULT '',
    city VARCHAR(80) NOT NULL DEFAULT '',
    district VARCHAR(80) NOT NULL DEFAULT '',
    detail VARCHAR(255) NOT NULL DEFAULT '',
    is_default TINYINT(1) NOT NULL DEFAULT 0,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    KEY idx_user_addresses_user (user_id),
    CONSTRAINT fk_user_addresses_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_user_addresses_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

await query(
  `CREATE TABLE IF NOT EXISTS vehicle_deposits (
    vehicle_id CHAR(36) PRIMARY KEY,
    customer_id CHAR(36) NOT NULL,
    amount_cents INT NOT NULL DEFAULT 0,
    paid_cents INT NOT NULL DEFAULT 0,
    status ENUM('unpaid', 'paid', 'refunded', 'waived') NOT NULL DEFAULT 'unpaid',
    paid_at DATETIME NULL,
    refunded_at DATETIME NULL,
    remark VARCHAR(255) NOT NULL DEFAULT '',
    updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    CONSTRAINT fk_vehicle_deposits_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_vehicle_deposits_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

await query(
  `CREATE TABLE IF NOT EXISTS deposit_refund_requests (
    id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
    customer_id CHAR(36) NOT NULL,
    vehicle_id CHAR(36) NOT NULL,
    user_id CHAR(36) NOT NULL,
    amount_cents INT NOT NULL,
    status ENUM('pending', 'approved', 'rejected') NOT NULL DEFAULT 'pending',
    reviewed_by CHAR(36) NULL,
    review_remark VARCHAR(255) NOT NULL DEFAULT '',
    requested_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    reviewed_at DATETIME NULL,
    updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    KEY idx_deposit_refunds_customer_status (customer_id, status, requested_at),
    KEY idx_deposit_refunds_vehicle_status (vehicle_id, status),
    KEY idx_deposit_refunds_user_time (user_id, requested_at),
    CONSTRAINT fk_deposit_refunds_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_deposit_refunds_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE,
    CONSTRAINT fk_deposit_refunds_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,
    CONSTRAINT fk_deposit_refunds_reviewer FOREIGN KEY (reviewed_by) REFERENCES users(id) ON DELETE SET NULL
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

await query(
  `CREATE TABLE IF NOT EXISTS vehicle_faults (
    id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
    customer_id CHAR(36) NOT NULL,
    vehicle_id CHAR(36) NOT NULL,
    level ENUM('warn', 'danger') NOT NULL DEFAULT 'warn',
    title VARCHAR(120) NOT NULL,
    description VARCHAR(500) NOT NULL DEFAULT '',
    status ENUM('open', 'processing', 'resolved') NOT NULL DEFAULT 'open',
    resolved_at DATETIME NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    KEY idx_vehicle_faults_vehicle_time (vehicle_id, created_at),
    KEY idx_vehicle_faults_customer_time (customer_id, created_at),
    CONSTRAINT fk_vehicle_faults_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_vehicle_faults_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

if (!(await foreignKeyExists('user_messages', 'fk_user_messages_fault'))) {
  await query(
    `ALTER TABLE user_messages
     ADD CONSTRAINT fk_user_messages_fault
     FOREIGN KEY (fault_id) REFERENCES vehicle_faults(id) ON DELETE SET NULL`
  )
}

await query(
  `CREATE TABLE IF NOT EXISTS vehicle_notification_states (
    vehicle_id CHAR(36) PRIMARY KEY,
    online_state ENUM('unknown', 'online', 'offline') NOT NULL DEFAULT 'unknown',
    battery_state ENUM('unknown', 'normal', 'low', 'critical', 'full') NOT NULL DEFAULT 'unknown',
    battery_percent DECIMAL(5,2) NULL,
    updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    KEY idx_vehicle_notification_online (online_state, updated_at),
    CONSTRAINT fk_vehicle_notification_states_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

if (!(await indexExists('vehicle_notification_states', 'idx_vehicle_notification_online'))) {
  await query(
    `ALTER TABLE vehicle_notification_states
     ADD KEY idx_vehicle_notification_online (online_state, updated_at)`
  )
}

await query(
  `CREATE TABLE IF NOT EXISTS password_reset_codes (
    id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
    customer_id CHAR(36) NOT NULL,
    user_id CHAR(36) NOT NULL,
    phone VARCHAR(40) NOT NULL,
    code VARCHAR(12) NOT NULL,
    expires_at DATETIME NOT NULL,
    used_at DATETIME NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    KEY idx_password_reset_codes_phone (phone, created_at),
    CONSTRAINT fk_password_reset_codes_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
    CONSTRAINT fk_password_reset_codes_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
  ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`
)

const [henhouses, messages, addresses, deposits, refundRequests, faults] = await Promise.all([
  query(`SELECT COUNT(*) AS count FROM henhouses`),
  query(`SELECT COUNT(*) AS count FROM user_messages`),
  query(`SELECT COUNT(*) AS count FROM user_addresses`),
  query(`SELECT COUNT(*) AS count FROM vehicle_deposits`),
  query(`SELECT COUNT(*) AS count FROM deposit_refund_requests`),
  query(`SELECT COUNT(*) AS count FROM vehicle_faults`)
])

console.log(JSON.stringify({
  henhouses: Number(henhouses[0].count),
  messages: Number(messages[0].count),
  addresses: Number(addresses[0].count),
  deposits: Number(deposits[0].count),
  refundRequests: Number(refundRequests[0].count),
  faults: Number(faults[0].count)
}, null, 2))

await pool.end()
