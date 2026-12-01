import { getToken } from '../stores/session'
import { showPushNotice } from '../stores/pushNotice'
import { fetchMessages, fetchSettings } from './businessApi'

let timer = null
let activeToken = ''
let latestId = null
let polling = false

export function startWebNotifications() {
  if (timer) return
  void poll()
  timer = setInterval(poll, 15000)
}

export function stopWebNotifications() {
  clearInterval(timer)
  timer = null
}

async function poll() {
  const token = getToken()
  if (token !== activeToken) {
    activeToken = token
    latestId = null
  }
  if (!token || polling || document.hidden) return
  polling = true
  const options = { token, redirectOnUnauthorized: false, timeout: 5000 }
  try {
    const [messages, settings] = await Promise.all([fetchMessages('', options), fetchSettings(options)])
    if (getToken() !== token || !timer || document.hidden) return
    const index = messages.findIndex((message) => message.id === latestId)
    const newest = latestId === null ? [] : messages.slice(0, index < 0 ? messages.length : index)
    latestId = messages[0]?.id ?? ''
    const message = newest.find((item) => !item.readAt)
    if (message && settings?.notificationsEnabled) {
      showPushNotice({
        title: message.title,
        content: message.content,
        payload: message
      })
    }
  } catch {
    // 下一轮轮询会重新读取站内消息。
  } finally {
    polling = false
  }
}
