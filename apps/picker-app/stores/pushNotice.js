import { shallowRef } from 'vue'

export const pushNotice = shallowRef(null)
const shownMessageIds = new Set()
let dismissTimer = null

export function dismissPushNotice() {
  clearTimeout(dismissTimer)
  dismissTimer = null
  pushNotice.value = null
}

export function resetPushNotices() {
  dismissPushNotice()
  shownMessageIds.clear()
}

export function showPushNotice(message) {
  const id = String(message.id ?? '')
  if (id) {
    if (shownMessageIds.has(id)) return
    shownMessageIds.add(id)
  }
  clearTimeout(dismissTimer)
  pushNotice.value = message
  dismissTimer = setTimeout(dismissPushNotice, 3000)
}
