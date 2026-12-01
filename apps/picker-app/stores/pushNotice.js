import { shallowRef } from 'vue'
import { getToken } from './session'

export const pushNotice = shallowRef(null)
let dismissTimer = null

export function dismissPushNotice() {
  clearTimeout(dismissTimer)
  pushNotice.value = null
}

export function showPushNotice(message) {
  dismissPushNotice()
  pushNotice.value = { ...message, token: getToken() }
  dismissTimer = setTimeout(dismissPushNotice, 4000)
}
