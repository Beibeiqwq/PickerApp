import { pool, query } from '../src/db.js'

try {
  const rows = await query(
    `SELECT COLUMN_NAME FROM information_schema.COLUMNS
     WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'vehicles'
       AND COLUMN_NAME IN ('public_id', 'binding_code')`
  )
  const columns = new Set(rows.map((row) => row.COLUMN_NAME))
  if (!columns.has('public_id')) {
    await query(`ALTER TABLE vehicles
      ADD public_id CHAR(34) NULL,
      ADD UNIQUE KEY uk_vehicles_public_id (public_id)`)
  }
  if (!columns.has('binding_code')) {
    await query(`ALTER TABLE vehicles
      ADD binding_code CHAR(24) NULL,
      ADD UNIQUE KEY uk_vehicles_binding_code (binding_code)`)
  }
  await query(`UPDATE vehicles
    SET public_id = CONCAT('v_', LOWER(HEX(RANDOM_BYTES(16)))), updated_at = updated_at
    WHERE public_id IS NULL`)
  console.log('Vehicle binding schema ready.')
} finally {
  await pool.end()
}
