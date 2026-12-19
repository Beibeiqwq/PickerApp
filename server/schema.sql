CREATE TABLE IF NOT EXISTS customers (
  id CHAR(36) PRIMARY KEY,
  name VARCHAR(120) NOT NULL,
  status ENUM('active', 'disabled') NOT NULL DEFAULT 'active',
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS customer_feature_settings (
  customer_id CHAR(36) NOT NULL,
  feature_key VARCHAR(40) NOT NULL,
  enabled TINYINT(1) NOT NULL,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  PRIMARY KEY (customer_id, feature_key),
  CONSTRAINT fk_feature_settings_customer FOREIGN KEY (customer_id) REFERENCES customers(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS users (
  id CHAR(36) PRIMARY KEY,
  customer_id CHAR(36) NOT NULL,
  username VARCHAR(80) NOT NULL,
  password_hash VARCHAR(255) NOT NULL,
  role ENUM('admin', 'user') NOT NULL DEFAULT 'user',
  display_name VARCHAR(120) NOT NULL DEFAULT '',
  phone VARCHAR(40) NOT NULL DEFAULT '',
  email VARCHAR(120) NOT NULL DEFAULT '',
  avatar_url VARCHAR(255) NOT NULL DEFAULT '',
  balance_cents INT NOT NULL DEFAULT 0,
  wechat_openid VARCHAR(64) NULL,
  status ENUM('active', 'disabled') NOT NULL DEFAULT 'active',
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  UNIQUE KEY uk_users_username (username),
  UNIQUE KEY uk_users_wechat_openid (wechat_openid),
  KEY idx_users_customer (customer_id),
  CONSTRAINT fk_users_customer FOREIGN KEY (customer_id) REFERENCES customers(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS henhouses (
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
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicles (
  id CHAR(36) PRIMARY KEY,
  public_id CHAR(34) NULL,
  binding_code CHAR(24) NULL,
  customer_id CHAR(36) NOT NULL,
  henhouse_id CHAR(36) NULL,
  name VARCHAR(120) NOT NULL,
  sn VARCHAR(120) NOT NULL,
  remark VARCHAR(255) NOT NULL DEFAULT '',
  status ENUM('active', 'disabled') NOT NULL DEFAULT 'active',
  last_online_at DATETIME NULL,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  UNIQUE KEY uk_vehicles_sn (sn),
  UNIQUE KEY uk_vehicles_public_id (public_id),
  UNIQUE KEY uk_vehicles_binding_code (binding_code),
  KEY idx_vehicles_customer (customer_id),
  KEY idx_vehicles_henhouse (henhouse_id),
  CONSTRAINT fk_vehicles_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
  CONSTRAINT fk_vehicles_henhouse FOREIGN KEY (henhouse_id) REFERENCES henhouses(id) ON DELETE SET NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS user_vehicles (
  user_id CHAR(36) NOT NULL,
  vehicle_id CHAR(36) NOT NULL,
  remark VARCHAR(255) NOT NULL DEFAULT '',
  lease_expires_at DATETIME NULL,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (user_id, vehicle_id),
  UNIQUE KEY uk_user_vehicles_vehicle (vehicle_id),
  KEY idx_user_vehicles_lease_expires (lease_expires_at),
  CONSTRAINT fk_user_vehicles_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,
  CONSTRAINT fk_user_vehicles_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicle_status_latest (
  vehicle_id CHAR(36) PRIMARY KEY,
  status_json JSON NOT NULL,
  overall_level VARCHAR(20) NOT NULL DEFAULT 'UNKNOWN',
  updated_at DATETIME NOT NULL,
  CONSTRAINT fk_status_latest_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicle_status_logs (
  id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
  vehicle_id CHAR(36) NOT NULL,
  overall_level VARCHAR(20) NOT NULL DEFAULT 'UNKNOWN',
  status_json JSON NOT NULL,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  KEY idx_status_logs_vehicle_time (vehicle_id, created_at),
  CONSTRAINT fk_status_logs_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicle_auth_keys (
  vehicle_id CHAR(36) PRIMARY KEY,
  auth_key_hash VARCHAR(255) NOT NULL,
  status ENUM('active', 'disabled') NOT NULL DEFAULT 'active',
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  CONSTRAINT fk_vehicle_auth_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicle_studio_relay_credentials (
  vehicle_id CHAR(36) PRIMARY KEY,
  token_hash VARCHAR(255) NOT NULL,
  status ENUM('active', 'disabled') NOT NULL DEFAULT 'active',
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  CONSTRAINT fk_vehicle_studio_relay_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicle_billing_settings (
  vehicle_id CHAR(36) PRIMARY KEY,
  mode ENUM('day', 'month') NOT NULL DEFAULT 'day',
  amount_cents INT NOT NULL DEFAULT 0,
  enabled TINYINT(1) NOT NULL DEFAULT 1,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  CONSTRAINT fk_vehicle_billing_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS daily_order_sequences (
  order_date DATE PRIMARY KEY,
  last_sequence INT UNSIGNED NOT NULL DEFAULT 0,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicle_billing_records (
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
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS account_transactions (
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
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS user_settings (
  user_id CHAR(36) PRIMARY KEY,
  customer_id CHAR(36) NOT NULL,
  notifications_enabled TINYINT(1) NOT NULL DEFAULT 1,
  privacy_mode_enabled TINYINT(1) NOT NULL DEFAULT 0,
  language VARCHAR(20) NOT NULL DEFAULT 'zh-CN',
  theme VARCHAR(20) NOT NULL DEFAULT 'light',
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  CONSTRAINT fk_user_settings_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
  CONSTRAINT fk_user_settings_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS user_wechat_subscriptions (
  user_id CHAR(36) NOT NULL,
  template_id VARCHAR(64) NOT NULL,
  status ENUM('accept', 'reject', 'ban', 'filter') NOT NULL DEFAULT 'reject',
  remaining_count INT UNSIGNED NOT NULL DEFAULT 0,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  PRIMARY KEY (user_id, template_id),
  CONSTRAINT fk_wechat_subscriptions_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS wechat_callback_events (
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
  CONSTRAINT fk_wechat_callback_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE SET NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS user_addresses (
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
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicle_deposits (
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
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS deposit_refund_requests (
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
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicle_faults (
  id BIGINT UNSIGNED PRIMARY KEY AUTO_INCREMENT,
  customer_id CHAR(36) NOT NULL,
  vehicle_id CHAR(36) NOT NULL,
  level ENUM('warn', 'danger') NOT NULL DEFAULT 'warn',
  title VARCHAR(120) NOT NULL,
  description VARCHAR(500) NOT NULL DEFAULT '',
  status ENUM('open', 'processing', 'resolved') NOT NULL DEFAULT 'open',
  handler_user_id CHAR(36) NULL,
  resolved_at DATETIME NULL,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  KEY idx_vehicle_faults_vehicle_time (vehicle_id, created_at),
  KEY idx_vehicle_faults_customer_time (customer_id, created_at),
  KEY idx_vehicle_faults_handler (handler_user_id),
  CONSTRAINT fk_vehicle_faults_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
  CONSTRAINT fk_vehicle_faults_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE,
  CONSTRAINT fk_vehicle_faults_handler FOREIGN KEY (handler_user_id) REFERENCES users(id) ON DELETE SET NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS user_push_devices (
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
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS user_messages (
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
  wechat_push_status ENUM('not_requested', 'pending', 'sent', 'skipped', 'failed') NOT NULL DEFAULT 'not_requested',
  wechat_template_id VARCHAR(64) NULL,
  wechat_push_attempts TINYINT UNSIGNED NOT NULL DEFAULT 0,
  wechat_push_error_code VARCHAR(40) NULL,
  wechat_push_error_message VARCHAR(255) NOT NULL DEFAULT '',
  wechat_push_next_attempt_at DATETIME NULL,
  wechat_push_sent_at DATETIME NULL,
  app_push_status ENUM('not_requested', 'pending', 'sent', 'skipped', 'failed') NOT NULL DEFAULT 'pending',
  app_push_attempts TINYINT UNSIGNED NOT NULL DEFAULT 0,
  app_push_error_message VARCHAR(255) NOT NULL DEFAULT '',
  app_push_next_attempt_at DATETIME NULL,
  app_push_sent_at DATETIME NULL,
  read_at DATETIME NULL,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  UNIQUE KEY uk_user_messages_support_delivery (message_type, fault_id, sender_user_id, user_id),
  UNIQUE KEY uk_user_messages_auto_delivery (event_type, event_key, user_id),
  KEY idx_user_messages_user_time (user_id, created_at),
  KEY idx_user_messages_customer_time (customer_id, created_at),
  KEY idx_user_messages_fault (fault_id),
  KEY idx_user_messages_sender (sender_user_id),
  KEY idx_user_messages_app_pending (app_push_status, app_push_next_attempt_at, id),
  KEY idx_user_messages_wechat_pending (wechat_push_status, wechat_push_next_attempt_at, id),
  CONSTRAINT fk_user_messages_customer FOREIGN KEY (customer_id) REFERENCES customers(id),
  CONSTRAINT fk_user_messages_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,
  CONSTRAINT fk_user_messages_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE SET NULL,
  CONSTRAINT fk_user_messages_fault FOREIGN KEY (fault_id) REFERENCES vehicle_faults(id) ON DELETE SET NULL,
  CONSTRAINT fk_user_messages_sender FOREIGN KEY (sender_user_id) REFERENCES users(id) ON DELETE SET NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS vehicle_notification_states (
  vehicle_id CHAR(36) PRIMARY KEY,
  online_state ENUM('unknown', 'online', 'offline') NOT NULL DEFAULT 'unknown',
  battery_state ENUM('unknown', 'normal', 'low', 'critical', 'full') NOT NULL DEFAULT 'unknown',
  battery_percent DECIMAL(5,2) NULL,
  task_state ENUM('unknown', 'idle', 'running', 'completed', 'failed') NOT NULL DEFAULT 'unknown',
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  KEY idx_vehicle_notification_online (online_state, updated_at),
  CONSTRAINT fk_vehicle_notification_states_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS password_reset_codes (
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
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
