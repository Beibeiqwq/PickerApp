import { API_BASE_URL } from '../config/api'

const UX_ASSET_BASE_URL = `${API_BASE_URL}/api/uploads-static/uxbox/images`

export const UX_IMAGES = {
  loginHero: `${UX_ASSET_BASE_URL}/login-hero.webp`,
  homeHero: `${UX_ASSET_BASE_URL}/home-hero.webp`,
  robotHero: `${UX_ASSET_BASE_URL}/robot-hero.webp`,
  henhouseDefault: `${UX_ASSET_BASE_URL}/henhouse-default.webp`
}

export const UX_ROBOT_IMAGES = [
  `${UX_ASSET_BASE_URL}/robot-card-1.webp`,
  `${UX_ASSET_BASE_URL}/robot-card-2.webp`,
  `${UX_ASSET_BASE_URL}/robot-card-3.webp`,
  `${UX_ASSET_BASE_URL}/robot-hero.webp`
]

export const UX_WAREHOUSE_IMAGES = [
  `${UX_ASSET_BASE_URL}/henhouse-default.webp`,
  `${UX_ASSET_BASE_URL}/henhouse-detail.webp`,
  `${UX_ASSET_BASE_URL}/henhouse-card-1.webp`,
  `${UX_ASSET_BASE_URL}/henhouse-card-2.webp`
]

export const UX_ROUTES = {
  henhouse_management: '/pages/henhouses/index',
  add_henhouse: '/pages/henhouses/add',
  henhouse_details: '/pages/henhouses/detail',
  edit_henhouse: '/pages/henhouses/edit',
  picker_robot_list: '/pages/robots/index',
  add_picker_robot: '/pages/robots/add',
  picker_robot_details: '/pages/robots/detail',
  picker_robot_rental_status: '/pages/robots/rental',
  picker_robot_daily_fee_details: '/pages/robots/daily-fee',
  picker_robot_deposit_info: '/pages/robots/deposit',
  top_up_account: '/pages/recharge/index',
  picker_robot_real_time_status: '/pages/robots/status',
  picker_robot_message_center: '/pages/messages/index',
  picker_robot_fault_details: '/pages/robots/fault',
  account_balance: '/pages/account/balance',
  recharge_success_confirmation: '/pages/recharge/success',
  recharge_history: '/pages/recharge/history',
  address_management: '/pages/addresses/index',
  login_page: '/pages/login/login',
  register_page: '/pages/register/index',
  forgot_password_page: '/pages/forgot-password/index',
  service_agreement: '/pages/legal/terms',
  privacy_policy: '/pages/legal/privacy',
  home_dashboard: '/pages/home/index',
  user_profile: '/pages/profile/index',
  edit_profile: '/pages/profile/edit',
  settings_page: '/pages/settings/index',
  admin_dashboard: '/pages/admin/index',
  admin_features: '/pages/admin/features',
  admin_users: '/pages/admin/users',
  admin_vehicles: '/pages/admin/vehicles',
  admin_vehicle_detail: '/pages/admin/vehicle-detail',
  admin_transactions: '/pages/admin/transactions',
  admin_deposits: '/pages/admin/deposits',
  admin_deposit_refunds: '/pages/admin/deposit-refunds',
  admin_announcements: '/pages/admin/announcements'
}

export const UX_TABS = [
  { id: 'home', label: '首页', pageId: 'home_dashboard', icon: 'home' },
  { id: 'henhouse', label: '鸡房', pageId: 'henhouse_management', icon: 'house' },
  { id: 'message', label: '消息', pageId: 'picker_robot_message_center', icon: 'message' },
  { id: 'profile', label: '我的', pageId: 'user_profile', icon: 'user' }
]

export const UX_ADMIN_TABS = [
  { id: 'home', label: '首页', pageId: 'home_dashboard', icon: 'home' },
  { id: 'henhouse', label: '小车', pageId: 'admin_vehicles', icon: 'bot' },
  { id: 'message', label: '消息', pageId: 'picker_robot_message_center', icon: 'message' },
  { id: 'profile', label: '我的', pageId: 'user_profile', icon: 'user' }
]

export const UX_ADMIN_FUNCTIONS = [
  { title: '功能开关', desc: '管理用户可用的自助功能', pageId: 'admin_features', icon: 'settings' },
  { title: '用户管理', desc: '维护用户和小车授权', pageId: 'admin_users', icon: 'user' },
  { title: '车辆管理', desc: '查看车辆状态，维护车辆和扣费规则', pageId: 'admin_vehicles', icon: 'truck' },
  { title: '押金管理', desc: '集中管理车辆押金和退还审核', pageId: 'admin_deposits', icon: 'wallet' },
  { title: '流水明细', desc: '查看账户充值和扣费流水', pageId: 'admin_transactions', icon: 'list' },
  { title: '发布公告', desc: '向全部活跃账号发布消息', pageId: 'admin_announcements', icon: 'bell' },
  { title: '消息中心', desc: '查看小车告警和系统消息', pageId: 'picker_robot_message_center', icon: 'message' }
]

export function getUxSidebarGroups(isAdminUser = false) {
  if (isAdminUser) {
    return [
      {
        title: '工作台',
        items: [
          { id: 'home', label: '管理首页', pageId: 'home_dashboard', icon: 'home' }
        ]
      },
      {
        title: '用户与设备',
        items: [
          { id: 'admin_users', label: '用户管理', pageId: 'admin_users', icon: 'user' },
          { id: 'admin_vehicles', label: '车辆管理', pageId: 'admin_vehicles', icon: 'truck' }
        ]
      },
      {
        title: '资金管理',
        items: [
          { id: 'admin_deposits', label: '押金管理', pageId: 'admin_deposits', icon: 'wallet' },
          { id: 'admin_refunds', label: '退押审核', pageId: 'admin_deposit_refunds', icon: 'check' },
          { id: 'admin_transactions', label: '流水明细', pageId: 'admin_transactions', icon: 'list' }
        ]
      },
      {
        title: '消息通知',
        items: [
          { id: 'message', label: '消息中心', pageId: 'picker_robot_message_center', icon: 'message' },
          { id: 'admin_announcements', label: '发布公告', pageId: 'admin_announcements', icon: 'bell' }
        ]
      },
      {
        title: '账号与设置',
        items: [
          { id: 'profile', label: '个人中心', pageId: 'user_profile', icon: 'user' },
          { id: 'admin_features', label: '功能开关', pageId: 'admin_features', icon: 'settings' },
          { id: 'settings', label: '应用设置', pageId: 'settings_page', icon: 'settings' }
        ]
      }
    ]
  }

  return [
    {
      title: '养殖与设备',
      items: [
        { id: 'home', label: '首页概览', pageId: 'home_dashboard', icon: 'home' },
        { id: 'henhouse', label: '鸡房管理', pageId: 'henhouse_management', icon: 'house' },
        { id: 'robots', label: '我的小车', pageId: 'picker_robot_list', icon: 'bot' },
        { id: 'rental', label: '租赁状态', pageId: 'picker_robot_rental_status', icon: 'calendar' },
        { id: 'message', label: '消息中心', pageId: 'picker_robot_message_center', icon: 'message' }
      ]
    },
    {
      title: '账户与财务',
      items: [
        { id: 'balance', label: '账户余额', pageId: 'account_balance', icon: 'wallet' },
        { id: 'recharge', label: '账户充值', pageId: 'top_up_account', icon: 'card' },
        { id: 'deposit', label: '押金信息', pageId: 'picker_robot_deposit_info', icon: 'package' }
      ]
    },
    {
      title: '个人与设置',
      items: [
        { id: 'profile', label: '个人信息', pageId: 'user_profile', icon: 'user' },
        { id: 'address', label: '收货地址', pageId: 'address_management', icon: 'location' },
        { id: 'settings', label: '应用设置', pageId: 'settings_page', icon: 'settings' }
      ]
    }
  ]
}

export const UX_GENERIC_PAGES = {
  recharge_success_confirmation: {
    title: '充值成功',
    activeTab: 'profile',
    showBack: true,
    sections: [
      { type: 'result', title: '充值成功', value: '¥0.00', description: '余额已更新。' },
      {
        type: 'actions',
        items: [
          { label: '查看余额', pageId: 'account_balance', primary: true },
          { label: '充值历史', pageId: 'recharge_history' }
        ]
      }
    ]
  }
}

export function getUxRoute(pageId) {
  return UX_ROUTES[pageId] || UX_ROUTES.home_dashboard
}

export function resolveUxImageUrl(value, fallback = '') {
  const text = String(value || '').trim()
  if (!text) return fallback
  if (/^(https?:)?\/\//.test(text) || /^(data|blob|file|wxfile):/.test(text)) return text
  if (text.startsWith('/static/')) return text
  if (text.startsWith('/uploads/')) return `${API_BASE_URL}/api/uploads-static/${text.slice('/uploads/'.length)}`
  return text.startsWith('/') ? `${API_BASE_URL}${text}` : text
}

export function pickUxImage(images, seed = '') {
  if (!Array.isArray(images) || images.length === 0) return ''
  const text = String(seed || '')
  let hash = 0
  for (let index = 0; index < text.length; index += 1) {
    hash = ((hash << 5) - hash + text.charCodeAt(index)) | 0
  }
  return images[Math.abs(hash) % images.length]
}

export function getUxRobotImage(item = {}) {
  const seed = item.id || item.sn || item.name || ''
  return resolveUxImageUrl(item.imageUrl || item.coverUrl || '', pickUxImage(UX_ROBOT_IMAGES, seed))
}

export function getUxWarehouseImage(item = {}) {
  const seed = item.id || item.name || item.location || ''
  return resolveUxImageUrl(item.imageUrl || '', pickUxImage(UX_WAREHOUSE_IMAGES, seed))
}
