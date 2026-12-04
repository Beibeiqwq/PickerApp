import { getRuntimePlatformInfo } from '../config/platform'
import { refreshViewport } from '../stores/viewport'

export function isTabletDevice() {
  const info = getRuntimePlatformInfo()
  if (info.isTablet) return true
  const state = refreshViewport()
  return Math.min(state.screenWidth, state.screenHeight) >= 600
}

export function applyScreenOrientationPolicy() {
  const state = refreshViewport()
  // #ifdef APP-PLUS
  try {
    if (typeof plus !== 'undefined' && plus.screen) {
      if (isTabletDevice()) {
        plus.screen.unlockOrientation()
      } else {
        plus.screen.lockOrientation('portrait-primary')
      }
    }
  } catch (error) {
    console.warn('Orientation lock skipped:', error)
  }
  // #endif
  return state
}

export function checkSystemNotificationPermission() {
  // #ifdef APP-PLUS
  try {
    if (typeof plus === 'undefined') {
      return { supported: false, granted: true }
    }
    const info = getRuntimePlatformInfo()
    if (info.isAndroid) {
      const main = plus.android.runtimeMainActivity()
      const manager = main.getSystemService('notification')
      const Build = plus.android.importClass('android.os.Build')
      const sdkVersion = Number(Build.VERSION.SDK_INT)
      if (sdkVersion >= 24) {
        const granted = Boolean(plus.android.invoke(manager, 'areNotificationsEnabled'))
        return { supported: true, granted, canRequest: sdkVersion >= 33, platform: 'android' }
      }
    }
    if (info.isIOS && typeof uni.getAppAuthorizeSetting === 'function') {
      const state = uni.getAppAuthorizeSetting().notificationAuthorized
      return { supported: true, granted: state === 'authorized', platform: 'ios' }
    }
  } catch (error) {
    console.warn('读取系统通知权限失败:', error)
  }
  // #endif

  return { supported: false, granted: true }
}

// #ifdef APP-PLUS
export function requestAndroidNotificationPermission() {
  const permission = 'android.permission.POST_NOTIFICATIONS'
  return new Promise((resolve, reject) => {
    plus.android.requestPermissions([permission], ({ granted, deniedAlways }) => {
      if (granted?.includes(permission)) return resolve('granted')
      resolve(deniedAlways?.includes(permission) ? 'settings' : 'denied')
    }, () => reject(new Error('申请通知权限失败，请在系统设置中开启通知')))
  })
}
// #endif

export async function openSystemNotificationSettings() {
  // #ifdef APP-PLUS
  try {
    if (typeof plus === 'undefined') return false
    const info = getRuntimePlatformInfo()
    if (info.isAndroid) {
      const main = plus.android.runtimeMainActivity()
      const pkName = main.getPackageName()
      const Intent = plus.android.importClass('android.content.Intent')
      const Build = plus.android.importClass('android.os.Build')
      let intent
      if (Number(Build.VERSION.SDK_INT) >= 26) {
        intent = new Intent('android.settings.APP_NOTIFICATION_SETTINGS')
        intent.putExtra('android.provider.extra.APP_PACKAGE', pkName)
      } else {
        intent = new Intent('android.settings.APP_NOTIFICATION_SETTINGS')
        intent.putExtra('app_package', pkName)
        intent.putExtra('app_uid', main.getApplicationInfo().plusGetAttribute('uid'))
      }
      main.startActivity(intent)
      return true
    }
  } catch (error) {
    console.warn('打开通知设置失败:', error)
  }
  if (typeof uni.openAppAuthorizeSetting === 'function') {
    return new Promise((resolve) => {
      uni.openAppAuthorizeSetting({ success: () => resolve(true), fail: () => resolve(false) })
    })
  }
  // #endif
  return false
}
