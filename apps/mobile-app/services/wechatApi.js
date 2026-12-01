export async function bindWechatAccount() {
  return { bound: false }
}

export async function fetchWechatSubscriptions() {
  return { configured: false, templates: [] }
}

export async function requestWechatSubscriptions() {
  throw new Error('手机 App 不支持微信小程序订阅消息')
}
