import { watch } from 'vue'
import { getToken, sessionRevision } from '../stores/session'
import { dismissPushNotice, resetPushNotices, showPushNotice } from '../stores/pushNotice'
import { fetchMessages, fetchSettings } from './businessApi'

const POLL_INTERVAL_MS = 15000
let timer = null
let activeToken = ''
let latestId = null
let notificationsEnabled = null
let pendingPoll = null

export function startMessageNotifications() {
  if (timer !== null) return
  timer = setInterval(poll, POLL_INTERVAL_MS)
  void poll()
}

export function stopMessageNotifications() {
  clearInterval(timer)
  timer = null
  pendingPoll = null
  dismissPushNotice()
}

// #ifdef APP-PLUS
export function showForegroundPushNotice(message) {
  if (isForeground() && syncSession() && notificationsEnabled !== false) {
    showPushNotice(message)
  }
}
// #endif

function isForeground() {
  // #ifdef H5
  if (document.hidden) return false
  // #endif
  return timer !== null
}

function syncSession() {
  const token = getToken()
  if (token !== activeToken) {
    activeToken = token
    latestId = null
    notificationsEnabled = null
    pendingPoll = null
    resetPushNotices()
  }
  return token
}

async function poll() {
  const token = syncSession()
  if (!token || pendingPoll || !isForeground()) return
  const attempt = Symbol()
  pendingPoll = attempt
  const options = { token, redirectOnUnauthorized: false, timeout: 5000 }
  try {
    const [messages, settings] = await Promise.all([fetchMessages('', options), fetchSettings(options)])
    if (pendingPoll !== attempt || getToken() !== token || !isForeground()) return
    const previousId = latestId
    latestId = String(messages[0]?.id ?? '')
    notificationsEnabled = Boolean(settings?.notificationsEnabled)
    if (previousId === null || !notificationsEnabled) return

    const index = messages.findIndex((message) => String(message.id) === previousId)
    const newest = index < 0 ? messages : messages.slice(0, index)
    const message = newest.find((item) => !item.readAt && !item.read)
    if (message) {
      showPushNotice({
        id: message.id,
        title: message.title,
        content: message.content,
        payload: message
      })
    }
  } catch {
    // 下一轮轮询会重新读取站内消息。
  } finally {
    if (pendingPoll === attempt) pendingPoll = null
  }
}

watch(sessionRevision, () => void poll(), { flush: 'sync' })
