const CONSENT_KEY = 'picker_harmony_privacy_consent_v1'

export function hasHarmonyPrivacyConsent() {
  return uni.getStorageSync(CONSENT_KEY) === true
}

export function saveHarmonyPrivacyConsent() {
  uni.setStorageSync(CONSENT_KEY, true)
}
