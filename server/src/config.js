import 'dotenv/config'

const isProduction = process.env.NODE_ENV === 'production'
const jwtSecret = process.env.JWT_SECRET || ''
const miniProgramState = ['developer', 'trial', 'formal'].includes(process.env.WECHAT_MINI_STATE)
  ? process.env.WECHAT_MINI_STATE
  : 'formal'

if (isProduction && !jwtSecret) {
  throw new Error('生产环境必须设置 JWT_SECRET')
}

export const config = {
  port: Number(process.env.PORT || 8080),
  env: process.env.NODE_ENV || 'development',
  isProduction,
  jwtSecret: jwtSecret || 'change-me-in-production',
  jwtExpiresIn: process.env.JWT_EXPIRES_IN || '7d',
  corsOrigins: (process.env.CORS_ORIGIN || '')
    .split(',')
    .map((item) => item.trim())
    .filter(Boolean),
  webDistDir: (process.env.WEB_DIST_DIR || '').trim(),
  appPush: {
    webhookUrl: (process.env.APP_PUSH_WEBHOOK_URL || process.env.UNIPUSH_CLOUD_URL || '').trim(),
    authToken: process.env.APP_PUSH_AUTH_TOKEN || ''
  },
  wechat: {
    appId: process.env.WECHAT_MINI_APP_ID || 'wx4b2f097cf33dec86',
    appSecret: process.env.WECHAT_MINI_APP_SECRET || '',
    messageToken: process.env.WECHAT_MESSAGE_TOKEN || '',
    messageAesKey: process.env.WECHAT_MESSAGE_AES_KEY || '',
    miniProgramState,
    templates: {
      repairProgress: {
        title: '报修进度通知',
        id: process.env.WECHAT_TEMPLATE_REPAIR_PROGRESS_ID || 'O1nkrdgZJPEZdwp5SpJ1STz9cuP294wVqlaWcIcuqtg'
      },
      deviceAlert: {
        title: '设备报警通知',
        id: process.env.WECHAT_TEMPLATE_DEVICE_ALERT_ID || '-4KlsOsJK0AEK3wk8-Kbae7wwXQN1xk2f4dV-od9COI'
      },
      deduction: {
        title: '扣款通知',
        id: process.env.WECHAT_TEMPLATE_DEDUCTION_ID || 'ZQuD9nDH7SMk5pP-NvNX3koHvldYlPpLnPUFeBFiy1g'
      },
      runtime: {
        title: '程序运行情况通知',
        id: process.env.WECHAT_TEMPLATE_RUNTIME_ID || 'WzvCCN-_NvJcDK8Z7ASsVuIgVMYg2G-8x-OLX4Q02Yo'
      },
      unread: {
        title: '未读消息提醒',
        id: process.env.WECHAT_TEMPLATE_UNREAD_ID || 'W7GgJfAkvBh5WvEApVarEct50a2w7WU7UMucB3aOekI'
      }
    }
  },
  mysql: {
    host: process.env.MYSQL_HOST || '127.0.0.1',
    port: Number(process.env.MYSQL_PORT || 3306),
    user: process.env.MYSQL_USER || 'root',
    password: process.env.MYSQL_PASSWORD || '',
    database: process.env.MYSQL_DATABASE || 'picker_app',
    waitForConnections: true,
    connectionLimit: Number(process.env.MYSQL_CONNECTION_LIMIT || 10),
    charset: 'utf8mb4'
  }
}
