import http from 'node:http'
import cors from 'cors'
import express from 'express'
import { fileURLToPath } from 'node:url'
import { config } from './config.js'
import authRouter from './routes/auth.js'
import vehicleRouter from './routes/vehicles.js'
import adminRouter from './routes/admin.js'
import meRouter from './routes/me.js'
import statusReportRouter from './routes/statusReport.js'
import businessRouter from './routes/business.js'
import uploadRouter from './routes/uploads.js'
import wechatRouter from './routes/wechat.js'
import pushRouter from './routes/push.js'
import { createWebHosting } from './webHosting.js'
import { createStudioGateway, studioConfig } from './studioGateway.js'
import { runAppPushScan } from './services/appPushService.js'
import { runScheduledBilling } from './services/billingService.js'
import {
  runLeaseNotificationScan,
  runOfflineVehicleScan
} from './services/automaticMessageService.js'
import { publishVehicleStatusSnapshots, setupStatusWebSocket } from './ws/statusHub.js'
import { runWechatPushScan } from './services/wechatPushService.js'

const app = express()
let studio
try {
  studio = studioConfig(process.env)
} catch (error) {
  console.error('Picker Studio gateway disabled:', error.message)
}
const studioGateway = createStudioGateway(studio)
const uploadRoot = fileURLToPath(new URL('../uploads/', import.meta.url))
const uploadStaticOptions = {
  maxAge: '30d',
  immutable: true
}

app.use(cors({
  origin: config.corsOrigins.length > 0
    ? config.corsOrigins
    : !config.isProduction
}))
app.use(express.json({ limit: '2mb' }))
app.use('/uploads', express.static(uploadRoot, uploadStaticOptions))
app.use('/api/uploads-static', express.static(uploadRoot, uploadStaticOptions))

app.get('/health', (req, res) => {
  res.json({ ok: true })
})

app.use('/api/auth', authRouter)
app.use('/api/me', meRouter)
app.use('/api/vehicles', vehicleRouter)
app.use('/api/admin', studioGateway.api, adminRouter)
app.use('/api/vehicle-status', statusReportRouter)
app.use('/api/uploads', uploadRouter)
app.use('/api/wechat', wechatRouter)
app.use('/api/push', pushRouter)
app.use('/api', businessRouter)
app.use(createWebHosting(config.webDistDir))

app.use((err, req, res, next) => {
  console.error(err)
  const statusCode = err.statusCode || err.status || 500
  res.status(statusCode).json({ message: err.message || '服务器错误' })
})

const server = http.createServer(app)
setupStatusWebSocket(server)
if (studioGateway.server) {
  studioGateway.server.on('error', (error) => {
    console.error('Picker Studio gateway unavailable:', error.message)
  })
  studioGateway.server.listen(studio.port, '127.0.0.1', () => {
    console.log(`Picker Studio gateway listening on 127.0.0.1:${studio.port}`)
  })
}

setInterval(async () => {
  try {
    const result = await runScheduledBilling()
    if (!result.skipped) {
      await publishVehicleStatusSnapshots(result.vehicleIds)
      console.log(`Billing finished: paid=${result.paid}, overdue=${result.overdue}`)
    }
  } catch (error) {
    console.error('Billing task failed', error)
  }
}, 60 * 1000)

let offlineScanRunning = false
setInterval(async () => {
  if (offlineScanRunning) return
  offlineScanRunning = true
  try {
    await runOfflineVehicleScan()
  } catch (error) {
    console.error('Offline notification task failed', error)
  } finally {
    offlineScanRunning = false
  }
}, 15 * 1000)

let leaseScanRunning = false
async function scanLeaseNotifications() {
  if (leaseScanRunning) return
  leaseScanRunning = true
  try {
    await runLeaseNotificationScan()
  } catch (error) {
    console.error('Lease notification task failed', error)
  } finally {
    leaseScanRunning = false
  }
}

setInterval(scanLeaseNotifications, 60 * 60 * 1000)
scanLeaseNotifications()

let wechatPushScanRunning = false
async function scanWechatPushes() {
  if (wechatPushScanRunning) return
  wechatPushScanRunning = true
  try {
    await runWechatPushScan()
  } catch (error) {
    console.error('WeChat push task failed', error)
  } finally {
    wechatPushScanRunning = false
  }
}

setInterval(scanWechatPushes, 5 * 1000)
scanWechatPushes()

if (config.appPush.webhookUrl) {
  let appPushScanRunning = false
  const scanAppPushes = async () => {
    if (appPushScanRunning) return
    appPushScanRunning = true
    try {
      await runAppPushScan()
    } catch (error) {
      console.error('App push task failed', error)
    } finally {
      appPushScanRunning = false
    }
  }

  setInterval(scanAppPushes, 5 * 1000)
  void scanAppPushes()
}

server.listen(config.port, () => {
  console.log(`Picker status server listening on ${config.port}`)
})
