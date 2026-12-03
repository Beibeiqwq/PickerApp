import { computed, ref } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import { request } from '../services/request'
import { getToken } from './session'

const state = ref({ token: '', features: null, failed: false })
let pending

export function refreshCustomerFeatures() {
  const token = getToken()
  if (!token) return
  if (pending?.token === token) return pending.promise

  if (state.value.token !== token) state.value = { token, features: null, failed: false }
  const promise = request({ url: '/api/me/features', method: 'GET', token })
    .then(({ data }) => {
      if (getToken() === token) state.value = { token, features: data, failed: false }
    })
    .catch(() => {
      if (getToken() === token) state.value = { token, features: null, failed: true }
    })
    .finally(() => {
      if (pending?.promise === promise) pending = undefined
    })
  pending = { token, promise }
  return promise
}

export function useCustomerFeatures() {
  const token = getToken()
  const features = computed(() => state.value.token === token ? state.value.features : null)
  const featuresFailed = computed(() => state.value.token === token && state.value.failed)

  onShow(refreshCustomerFeatures)
  return { features, featuresFailed, refreshCustomerFeatures }
}

export function useRegistrationStatus() {
  const registrationEnabled = ref(null)
  const registrationFailed = ref(false)

  async function loadRegistrationStatus() {
    registrationFailed.value = false
    try {
      const { enabled } = await request({
        url: '/api/auth/registration-status', method: 'GET', token: ''
      })
      registrationEnabled.value = enabled
    } catch {
      registrationEnabled.value = null
      registrationFailed.value = true
    }
  }

  onShow(loadRegistrationStatus)
  return { registrationEnabled, registrationFailed, loadRegistrationStatus }
}
