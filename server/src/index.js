import http from 'node:http'
import cors from 'cors'
import express from 'express'
import { fileURLToPath } from 'node:url'
import { config } from './config.js'
import { pool } from './db.js'
import authRouter from './routes/auth.js'
import vehicleRouter from './routes/vehicles.js'
import adminRouter from './routes/admin.js'
import meRouter from './routes/me.js'
import statusReportRouter from './routes/statusReport.js'
import { createRouteMapReadRouter, createRouteMapUploadRouter } from './routes/routeMaps.js'
import businessRouter from './routes/business.js'
import uploadRouter from './routes/uploads.js'
import wechatRouter from './routes/wechat.js'
import pushRouter from './routes/push.js'
import { createWebHosting } from './webHosting.js'
import { createStudioGateway, studioConfig } from './studioGateway.js'
import { startBackgroundJobs } from './jobs/backgroundJobs.js'
import { createRuntimeMonitor } from './runtimeMonitor.js'
import { setupStatusWebSocket } from './ws/statusHub.js'

const app = express()
const runtime = createRuntimeMonitor(pool, config.mysql.connectionLimit)
let studio
try {
  studio = studioConfig(process.env)
} catch (error) {
  console.error('Picker Studio gateway disabled:', error.message)
}
const studioGateway = createStudioGateway(studio)
const uploadRoot = fileURLToPath(new URL('../uploads/', import.meta.url))
const uploadStaticOptions = {
  dotfiles: 'ignore',
  maxAge: '30d',
  immutable: true
}

app.use(cors({
  origin: config.corsOrigins.length > 0
    ? config.corsOrigins
    : !config.isProduction
}))
app.post('/api/vehicle-status/report', runtime.observeStatusReport)
app.use('/api/vehicle-status', createRouteMapUploadRouter())
app.use(express.json({ limit: '2mb' }))
app.use('/uploads', express.static(uploadRoot, uploadStaticOptions))
app.use('/api/uploads-static', express.static(uploadRoot, uploadStaticOptions))

app.get('/health', (req, res) => {
  res.json({ ok: true })
})

app.get('/ready', async (req, res) => {
  const ok = await runtime.checkDatabaseReady()
  res.set('Cache-Control', 'no-store').status(ok ? 200 : 503).json({ ok })
})

app.use('/api/auth', authRouter)
app.use('/api/me', meRouter)
app.use('/api/vehicles', createRouteMapReadRouter(), vehicleRouter)
app.use('/api/admin', studioGateway.api, adminRouter)
app.use('/api/vehicle-status', statusReportRouter)
app.use('/api/uploads', uploadRouter)
app.use('/api/wechat', wechatRouter)
app.use('/api/push', pushRouter)
app.use('/api', businessRouter)
app.use(createWebHosting(config.webDistDir))

app.use((err, req, res, next) => {
  // A body-parser error can include the entire request, including vehicle credentials.
  if (err.type === 'entity.parse.failed') return res.status(400).json({ message: 'JSON 请求格式无效' })
  if (err.type === 'entity.too.large') return res.status(413).json({ message: '请求内容超过大小限制' })
  if (err.type?.startsWith('request.')) console.error(err.type)
  else console.error(err)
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

server.listen(config.port, () => {
  runtime.startLogging(startBackgroundJobs())
  console.log(`Picker status server listening on ${config.port}`)
})
