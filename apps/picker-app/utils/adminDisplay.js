export function adminMoney(cents) {
  return (Number(cents || 0) / 100).toFixed(2).replace(/\B(?=(\d{3})+\.)/g, ',')
}

export function adminTime(value) {
  if (!value) return '—'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  const pad = (number) => String(number).padStart(2, '0')
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`
}

export function adminUserName(user) {
  return user.display_name || user.username
}

export function adminRole(role) {
  return role === 'admin' ? '管理员' : '普通用户'
}
