import { pool, query } from '../src/db.js'

try {
  await query(`
    CREATE TABLE IF NOT EXISTS vehicle_studio_relay_credentials (
      vehicle_id CHAR(36) PRIMARY KEY,
      token_hash VARCHAR(255) NOT NULL,
      status ENUM('active', 'disabled') NOT NULL DEFAULT 'active',
      created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
      updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
      CONSTRAINT fk_vehicle_studio_relay_vehicle FOREIGN KEY (vehicle_id) REFERENCES vehicles(id) ON DELETE CASCADE
    ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4
  `)
  console.log('Studio relay schema ready.')
} finally {
  await pool.end()
}
