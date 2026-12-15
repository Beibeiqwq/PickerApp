import { getUxRoute, UX_ROUTES } from '../data/uxbox'
import { getCurrentUser, getToken } from '../stores/session'
// #ifdef APP-HARMONY
import { hasHarmonyPrivacyConsent } from '../stores/harmonyPrivacy'
// #endif

let pendingPush = null

export function takePushTarget() {
  if (!pendingPush) return ''
  const payload = pendingPush
  pendingPush = null
  return isPushForCurrentUser(payload) ? resolvePushTargetUrl(payload) : ''
}

export function smartBack(fallbackPageId = 'home_dashboard') {
  // #ifdef APP-HARMONY
  if (!hasHarmonyPrivacyConsent()) {
    uni.navigateBack({ fail: () => uni.reLaunch({ url: '/pages/index/harmony-privacy' }) })
    return
  }
  // #endif
  try {
    const pages = typeof getCurrentPages === 'function' ? getCurrentPages() : []
    if (Array.isArray(pages) && pages.length > 1) {
      uni.navigateBack({
        fail: () => {
          uni.reLaunch({ url: getUxRoute(fallbackPageId) })
        }
      })
      return
    }
  } catch {}

  uni.reLaunch({ url: getUxRoute(fallbackPageId) })
}

export function parsePushPayload(payload) {
  if (typeof payload === 'string') {
    try {
      payload = JSON.parse(payload)
    } catch {
      return {}
    }
  }
  return payload && typeof payload === 'object' ? payload : {}
}

export function isPushForCurrentUser(payload) {
  return !payload.userId || payload.userId === getCurrentUser()?.id
}

export function resolvePushTargetUrl(rawPayload) {
  const payload = parsePushPayload(rawPayload)
  const targetUrl = typeof payload.targetUrl === 'string' ? payload.targetUrl : ''
  if (Object.values(UX_ROUTES).includes(targetUrl.split('?')[0])) return targetUrl

  const user = getCurrentUser()
  const isAdminUser = user?.role === 'admin'
  const type = String(payload.type || payload.messageType || '')
  const eventType = String(payload.eventType || '')
  const vehicleId = String(payload.vehicleId || '')
  const faultId = String(payload.faultId || '')
  const eventKey = String(payload.eventKey || payload.requestId || '')
  const vehicleQuery = vehicleId ? `?vehicleId=${encodeURIComponent(vehicleId)}` : ''

  if (type === 'deposit_refund_request' && isAdminUser) {
    const reqQuery = eventKey ? `?requestId=${encodeURIComponent(eventKey)}` : ''
    return `${getUxRoute('admin_deposit_refunds')}${reqQuery}`
  }

  if (
    type === 'deposit_refund_request' ||
    type.startsWith('deposit_refund_') || eventType.startsWith('deposit_refund_')
  ) {
    return `${getUxRoute('picker_robot_deposit_info')}${vehicleQuery}`
  }

  if (
    type === 'vehicle_alert' ||
    type === 'support_request' ||
    Boolean(faultId) ||
    eventType.startsWith('fault_')
  ) {
    const query = faultId
      ? `?id=${encodeURIComponent(faultId)}${vehicleId ? `&vehicleId=${encodeURIComponent(vehicleId)}` : ''}`
      : vehicleQuery
    return `${getUxRoute('picker_robot_fault_details')}${query}`
  }

  if (['vehicle_online', 'vehicle_offline'].includes(eventType) || eventType.startsWith('battery_')) {
    return `${getUxRoute('picker_robot_real_time_status')}${vehicleQuery}`
  }

  if (['balance_insufficient', 'billing_paid', 'overdue_settled'].includes(eventType)) {
    return getUxRoute('account_balance')
  }

  if (eventType.startsWith('lease_')) {
    return `${getUxRoute('picker_robot_rental_status')}${vehicleQuery}`
  }

  return `${getUxRoute('picker_robot_message_center')}${vehicleQuery}`
}

export function navigateByPushPayload(rawPayload) {
  const payload = parsePushPayload(rawPayload)
  if (getToken() && !isPushForCurrentUser(payload)) return

  const pages = getCurrentPages()
  const currentRoute = pages[pages.length - 1]?.route
  if (!currentRoute || currentRoute === 'pages/index/index') {
    pendingPush = payload
    return
  }
  if (!getToken()) {
    pendingPush = payload
    if (currentRoute !== 'pages/login/login') uni.reLaunch({ url: getUxRoute('login_page') })
    return
  }
  const targetUrl = resolvePushTargetUrl(payload)
  uni.navigateTo({
    url: targetUrl,
    fail: () => {
      uni.reLaunch({ url: targetUrl })
    }
  })
}
