import { pool, query } from '../src/db.js'

try {
  await query(`CREATE TABLE IF NOT EXISTS customer_feature_settings (
  customer_id CHAR(36) NOT NULL,
  feature_key VARCHAR(40) NOT NULL,
  enabled TINYINT(1) NOT NULL,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  PRIMARY KEY (customer_id, feature_key),
  CONSTRAINT fk_feature_settings_customer FOREIGN KEY (customer_id) REFERENCES customers(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4`)
  console.log('Customer feature settings schema ready.')
} finally {
  await pool.end()
}
