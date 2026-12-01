const DEFAULT_API_BASE_URL = 'https://applet.alzg.cn'
const DEFAULT_WS_BASE_URL = 'wss://applet.alzg.cn'

function resolveApiBaseUrl() {
  // #ifdef H5
  if (typeof window !== 'undefined') {
    if (window.__PICKER_API_BASE_URL__) {
      return String(window.__PICKER_API_BASE_URL__).replace(/\/+$/, '')
    }
    const { protocol, hostname, origin } = window.location || {}
    if (
      origin &&
      (protocol === 'http:' || protocol === 'https:') &&
      hostname &&
      (!import.meta.env.DEV || (hostname !== 'localhost' && hostname !== '127.0.0.1'))
    ) {
      return origin.replace(/\/+$/, '')
    }
  }
  // #endif
  return DEFAULT_API_BASE_URL
}

function resolveWsBaseUrl(httpBaseUrl) {
  // #ifdef H5
  if (typeof window !== 'undefined' && window.__PICKER_WS_BASE_URL__) {
    return String(window.__PICKER_WS_BASE_URL__).replace(/\/+$/, '')
  }
  // #endif
  if (httpBaseUrl.startsWith('https://')) {
    return `wss://${httpBaseUrl.slice('https://'.length)}`
  }
  if (httpBaseUrl.startsWith('http://')) {
    return `ws://${httpBaseUrl.slice('http://'.length)}`
  }
  return DEFAULT_WS_BASE_URL
}

export const API_BASE_URL = resolveApiBaseUrl()
export const STATUS_WS_BASE_URL = resolveWsBaseUrl(API_BASE_URL)
