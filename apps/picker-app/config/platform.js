let compilePlatform = 'mobile-app'
let isWechatMiniProgram = false
let isAppPlus = false
let isH5 = false

// #ifdef MP-WEIXIN
compilePlatform = 'wechat-miniapp'
isWechatMiniProgram = true
// #endif

// #ifdef APP-PLUS
compilePlatform = 'mobile-app'
isAppPlus = true
// #endif

// #ifdef H5
compilePlatform = 'pc-web'
isH5 = true
// #endif

export const PLATFORM = compilePlatform
export const IS_WECHAT_MINI_PROGRAM = isWechatMiniProgram
export const IS_APP_PLUS = isAppPlus
export const IS_H5 = isH5
export const ENABLE_WECHAT_SUBSCRIPTIONS = isWechatMiniProgram
export const ENABLE_APP_PUSH = isAppPlus

export function getRuntimePlatformInfo() {
  let sys = {}
  try {
    // #ifdef MP-WEIXIN
    sys = uni.getDeviceInfo() || {}
    const platform = String(sys.platform || sys.osName || '').toLowerCase()
    if (platform === 'ohos' || platform === 'harmonyos') {
      sys = { ...sys, osName: 'harmonyos' }
    }
    // #endif
    // #ifndef MP-WEIXIN
    sys = uni.getSystemInfoSync() || {}
    // #endif
  } catch {
    sys = {}
  }

  const osRaw = String(sys.osName || sys.platform || '').toLowerCase()
  const modelRaw = String(sys.model || '').toLowerCase()
  const deviceType = String(sys.deviceType || '').toLowerCase()
  const isIOS = osRaw.includes('ios') || modelRaw.includes('iphone') || modelRaw.includes('ipad')
  const isAndroid = osRaw.includes('android')
  const shortSide = Math.min(
    Number(sys.screenWidth || sys.windowWidth || 375),
    Number(sys.screenHeight || sys.windowHeight || 667)
  )
  const isTablet = deviceType === 'pad' || modelRaw.includes('ipad') || (isAppPlus && shortSide >= 600)

  let terminalLabel = '移动终端'
  if (isWechatMiniProgram) {
    terminalLabel = '微信小程序'
    // #ifdef MP-WEIXIN
    if (osRaw === 'harmonyos') terminalLabel = 'HarmonyOS 微信小程序'
    // #endif
  } else if (isH5) {
    terminalLabel = Number(sys.windowWidth || 1280) >= 768 ? 'PC 网页端' : '移动网页端'
  } else if (isTablet) {
    terminalLabel = isIOS ? 'iPad 平板端' : 'Android 平板端'
  } else if (isIOS) {
    terminalLabel = 'iOS 手机端'
  } else if (isAndroid) {
    terminalLabel = 'Android 手机端'
  }

  return {
    platform: PLATFORM,
    osName: isIOS ? 'ios' : isAndroid ? 'android' : (osRaw || 'unknown'),
    isIOS,
    isAndroid,
    isTablet,
    isPhone: !isTablet && !isH5,
    isMiniProgram: isWechatMiniProgram,
    isApp: isAppPlus,
    isH5,
    terminalLabel,
    brand: String(sys.brand || sys.deviceBrand || ''),
    model: String(sys.model || sys.deviceModel || ''),
    osVersion: String(sys.osVersion || sys.system || '')
  }
}
