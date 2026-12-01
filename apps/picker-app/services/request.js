import { API_BASE_URL } from '../config/api'
import { clearSession, getToken } from '../stores/session'

export function request({ token = getToken(), redirectOnUnauthorized = true, ...options }) {
  const header = {
    ...(options.header || {})
  }

  if (token) {
    header.Authorization = `Bearer ${token}`
  }

  return new Promise((resolve, reject) => {
    uni.request({
      ...options,
      url: `${API_BASE_URL}${options.url}`,
      header,
      success: (res) => {
        if (res.statusCode === 401) {
          if (redirectOnUnauthorized && getToken() === token) {
            clearSession()
            uni.reLaunch({ url: '/pages/login/login' })
          }
          reject(new Error('登录已失效'))
          return
        }

        if (res.statusCode >= 200 && res.statusCode < 300) {
          resolve(res.data)
          return
        }

        const error = new Error(res.data?.message || '请求失败')
        error.statusCode = res.statusCode
        reject(error)
      },
      fail: (error) => {
        reject(error)
      }
    })
  })
}
