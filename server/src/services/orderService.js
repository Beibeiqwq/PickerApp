export const ORDER_PREFIX = Object.freeze({
  recharge: 'CZ',
  billing: 'KF',
  deposit: 'YJ',
  adjustment: 'TZ'
})

function pad(value) {
  return String(value).padStart(2, '0')
}

function normalizeDate(value) {
  const date = new Date(value)
  return Number.isNaN(date.getTime()) ? new Date() : date
}

export function formatOrderDate(value) {
  const date = normalizeDate(value)
  return `${date.getFullYear()}${pad(date.getMonth() + 1)}${pad(date.getDate())}`
}

export function buildOrderNo(prefix, createdAt, sequence) {
  return `${prefix}${formatOrderDate(createdAt)}${String(sequence).padStart(3, '0')}`
}

export async function nextOrderNo(connection, prefix, createdAt = new Date()) {
  const dateText = formatOrderDate(createdAt)
  const orderDate = `${dateText.slice(0, 4)}-${dateText.slice(4, 6)}-${dateText.slice(6, 8)}`

  await connection.execute(
    `INSERT INTO daily_order_sequences (order_date, last_sequence)
     VALUES (?, LAST_INSERT_ID(1))
     ON DUPLICATE KEY UPDATE last_sequence = LAST_INSERT_ID(last_sequence + 1)`,
    [orderDate]
  )
  const [rows] = await connection.execute(`SELECT LAST_INSERT_ID() AS sequence`)
  return buildOrderNo(prefix, createdAt, Number(rows[0].sequence))
}

export function transactionOrderPrefix(row = {}) {
  if (row.type === 'recharge') return ORDER_PREFIX.recharge
  if (String(row.remark || '').startsWith('deposit ')) return ORDER_PREFIX.deposit
  if (row.type === 'adjust') return ORDER_PREFIX.adjustment
  return ORDER_PREFIX.billing
}
