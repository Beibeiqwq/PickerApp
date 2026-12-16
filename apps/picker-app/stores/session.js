import { ref } from 'vue'

// #ifdef APP-HARMONY
import { hasHarmonyPrivacyConsent } from './harmonyPrivacy'
// #endif

const TOKEN_KEY = 'picker_token'
const USER_KEY = 'picker_user'
export const sessionRevision = ref(0)

export function getToken() {
  // #ifdef APP-HARMONY
  if (!hasHarmonyPrivacyConsent()) return ''
  // #endif
  return uni.getStorageSync(TOKEN_KEY) || ''
}

export function getCurrentUser() {
  // #ifdef APP-HARMONY
  if (!hasHarmonyPrivacyConsent()) return null
  // #endif
  return uni.getStorageSync(USER_KEY) || null
}

export function setSession(token, user) {
  uni.setStorageSync(TOKEN_KEY, token)
  uni.setStorageSync(USER_KEY, user)
  sessionRevision.value += 1
}

export function updateCurrentUser(patch) {
  const current = getCurrentUser() || {}
  const next = {
    ...current,
    ...patch
  }
  uni.setStorageSync(USER_KEY, next)
  return next
}

export function clearSession() {
  uni.removeStorageSync(TOKEN_KEY)
  uni.removeStorageSync(USER_KEY)
  sessionRevision.value += 1
}

export function isAdmin(user = getCurrentUser()) {
  return user?.role === 'admin'
}
