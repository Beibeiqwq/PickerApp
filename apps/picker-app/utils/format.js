const pad = (number) => String(number).padStart(2, '0')

function localDate(date) {
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`
}

export function moneyText(cents) {
  return (Number(cents || 0) / 100).toFixed(2)
}

export function formatTime(value) {
  if (!value || value === '-') return '-'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  return `${localDate(date)} ${pad(date.getHours())}:${pad(date.getMinutes())}`
}

export function formatDate(value) {
  if (!value || value === '-') return ''
  const datePrefix = String(value).match(/^\d{4}-\d{2}-\d{2}/)
  if (datePrefix) return datePrefix[0]
  const date = new Date(value)
  return Number.isNaN(date.getTime()) ? value : localDate(date)
}
