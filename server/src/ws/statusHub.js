import { WebSocketServer } from 'ws'
import jwt from 'jsonwebtoken'
import { config } from '../config.js'
import { query } from '../db.js'
import { resolveVehicleAccess } from '../middleware/auth.js'
import {
  fetchOverdueItemsForVehicle,
  formatMoney,
  isVehicleBillingBlocked
} from '../services/billingService.js'
import {
  createDepositBlockedStatus,
  getVehicleDepositState
} from '../services/depositService.js'
import { parseStatusJson } from '../utils/statusNormalizer.js'
import { isVehicleOnline, vehicleOnlineRemainingMs } from '../utils/vehicleOnline.js'

const subscriptions = new Map()
let broadcastSequence = 0
const HEARTBEAT_INTERVAL_MS = 30 * 1000
const ACCESS_REVOKED_CLOSE_CODE = 4003
const ACCESS_REVOKED_MESSAGE = '账号或车辆权限已变更，实时状态连接已断开'
const BILLING_BLOCKED_REASON = '\u6b20\u8d39\u6682\u505c'

export function setupStatusWebSocket(server) {
  const wss = new WebSocketServer({ noServer: true })
  const heartbeatTimer = setInterval(() => {
    for (const ws of wss.clients) {
      if (ws.isAlive === false) {
        ws.terminate()
        continue
      }

      ws.isAlive = false
      try {
        ws.ping()
      } catch {
        ws.terminate()
      }
    }
  }, HEARTBEAT_INTERVAL_MS)

  wss.on('close', () => clearInterval(heartbeatTimer))

  server.on('upgrade', async (req, socket, head) => {
    try {
      const url = new URL(req.url, `http://${req.headers.host}`)
      const matched = url.pathname.match(/^\/ws\/vehicles\/([^/]+)\/status$/)
      if (!matched) return

      const token = url.searchParams.get('token')
      const vehicleRef = matched[1]
      const user = await getUserFromToken(token)
      const vehicleId = await resolveVehicleAccess(user, vehicleRef)
      if (!vehicleId) {
        socket.write('HTTP/1.1 403 Forbidden\r\n\r\n')
        socket.destroy()
        return
      }

      wss.handleUpgrade(req, socket, head, (ws) => {
        wss.emit('connection', ws, req, { vehicleId, vehicleRef, user })
      })
    } catch {
      socket.write('HTTP/1.1 401 Unauthorized\r\n\r\n')
      socket.destroy()
    }
  })

  wss.on('connection', (ws, req, { vehicleId, vehicleRef, user }) => {
    ws.isAlive = true
    ws.userId = user.id
    ws.customerId = user.customer_id
    ws.role = user.role
    ws.vehicleId = vehicleId
    ws.vehicleRef = vehicleRef
    ws.on('pong', () => {
      ws.isAlive = true
    })
    addSubscription(vehicleId, ws)
    ws.on('close', () => removeSubscription(vehicleId, ws))
  })
  return wss
}

export async function publishVehicleStatus(vehicleId, status, reportedAt = status.updatedAt) {
  const clients = subscriptions.get(vehicleId)
  if (!clients) return

  const sequence = ++broadcastSequence
  const reportTime = new Date(reportedAt).getTime() || 0
  const billingByScope = new Map()
  const depositByCustomer = new Map()
  await Promise.all([...clients].map(async (ws) => {
    if (ws.revoked) {
      removeSubscription(vehicleId, ws)
      return
    }
    if (ws.readyState === ws.OPEN) {
      try {
        const billingScope = billingScopeForSocket(ws)
        const billingKey = JSON.stringify(billingScope)
        if (!billingByScope.has(billingKey)) {
          billingByScope.set(billingKey, loadBillingState(vehicleId, billingScope))
        }
        if (!depositByCustomer.has(ws.customerId)) {
          depositByCustomer.set(ws.customerId, getVehicleDepositState(vehicleId, { customerId: ws.customerId }))
        }
        const [billingState, depositState] = await Promise.all([
          billingByScope.get(billingKey),
          depositByCustomer.get(ws.customerId)
        ])
        if (ws.revoked || ws.readyState !== ws.OPEN) return
        // A later report can finish its billing and deposit queries first.
        const last = ws.lastStatusBroadcast
        if (last && (reportTime < last.reportTime || (reportTime === last.reportTime && sequence < last.sequence))) return

        const payload = buildStatusPayloadForClient(vehicleId, status, ws, billingState, depositState)
        ws.send(JSON.stringify(payload))
        ws.lastStatusBroadcast = { reportTime, sequence }
      } catch (error) {
        console.error('Failed to publish vehicle status', error)
      }
    }
  }))
}

export async function publishVehicleStatusSnapshots(vehicleIds) {
  const ids = [...new Set((vehicleIds || []).filter(Boolean))]
  await Promise.all(ids.map((vehicleId) => publishVehicleStatusSnapshot(vehicleId)))
}

export async function publishVehicleStatusSnapshot(vehicleId) {
  if (!subscriptions.has(vehicleId)) return
  const { status, reportedAt } = await loadLatestVehicleStatus(vehicleId)
  await publishVehicleStatus(vehicleId, status, reportedAt)
}

export function buildBillingStatusPayload(status = {}, billingState = {}) {
  const overdueCents = Number(billingState.overdueCents || 0)
  const billingBlocked = Boolean(billingState.billingBlocked || overdueCents > 0)
  return {
    ...status,
    billingStatus: billingState.billingStatus || (billingBlocked ? 'overdue' : 'normal'),
    billingBlocked,
    overdueCents,
    overdueCount: Number(billingState.overdueCount || 0),
    billingReason: billingState.billingReason || (billingBlocked ? BILLING_BLOCKED_REASON : ''),
    billingMessage: billingState.billingMessage || defaultBillingMessage(billingBlocked, overdueCents),
    overdueItems: Array.isArray(billingState.overdueItems) ? billingState.overdueItems : []
  }
}

export function invalidateUserStatusSubscriptions(userId, message = ACCESS_REVOKED_MESSAGE) {
  return invalidateStatusSubscriptions((ws) => ws.userId === userId, message)
}

export function invalidateVehicleStatusSubscriptions(vehicleId, message = ACCESS_REVOKED_MESSAGE) {
  return invalidateStatusSubscriptions((ws) => ws.vehicleId === vehicleId, message)
}

function invalidateStatusSubscriptions(matcher, message) {
  let count = 0
  for (const clients of subscriptions.values()) {
    for (const ws of [...clients]) {
      if (!matcher(ws)) continue
      revokeSubscription(ws, message)
      count += 1
    }
  }
  return count
}

function revokeSubscription(ws, message) {
  ws.revoked = true
  sendControlMessage(ws, {
    type: 'access_revoked',
    message
  })
  removeSubscription(ws.vehicleId, ws)

  if (ws.readyState === ws.OPEN || ws.readyState === ws.CONNECTING) {
    ws.close(ACCESS_REVOKED_CLOSE_CODE, 'access revoked')
    return
  }
  ws.terminate()
}

function sendControlMessage(ws, data) {
  if (ws.readyState !== ws.OPEN) return
  try {
    ws.send(JSON.stringify(data))
  } catch {
    ws.terminate()
  }
}

function addSubscription(vehicleId, ws) {
  if (!subscriptions.has(vehicleId)) {
    subscriptions.set(vehicleId, new Set())
  }
  subscriptions.get(vehicleId).add(ws)
}

function removeSubscription(vehicleId, ws) {
  const clients = subscriptions.get(vehicleId)
  if (!clients) return
  clients.delete(ws)
  if (clients.size === 0) subscriptions.delete(vehicleId)
}

async function getUserFromToken(token) {
  if (!token) return null
  const payload = jwt.verify(token, config.jwtSecret)
  const rows = await query(
    `SELECT id, customer_id, username, role, display_name, status
     FROM users
     WHERE id = ? AND status = 'active'
     LIMIT 1`,
    [payload.sub]
  )
  return rows[0] || null
}

function buildStatusPayloadForClient(vehicleId, status, ws, billingState, depositState) {
  if (ws.role !== 'admin' && depositState.depositBlocked) {
    return buildBillingStatusPayload(createDepositBlockedStatus(ws.vehicleRef, depositState), billingState)
  }
  const onlineRemainingMs = status.connected ? vehicleOnlineRemainingMs(status.updatedAt) : 0
  const snapshot = status.connected && !onlineRemainingMs ? createOfflineStatus(vehicleId, status.updatedAt) : status
  const publicSnapshot = statusForClient(snapshot, ws.vehicleRef, ws.role, vehicleId)
  return buildBillingStatusPayload({ ...publicSnapshot, ...depositState, onlineRemainingMs }, billingState)
}

export function statusForClient(status, vehicleRef, role, vehicleId) {
  if (role === 'admin') return status
  const { vehicle_id, ...data } = status
  const snapshot = { ...data, vehicleId: vehicleRef }
  // Older reports can repeat the vehicle ID in device metadata.
  const json = JSON.stringify(snapshot)
  const encodedId = JSON.stringify(vehicleId).slice(1, -1)
  const encodedRef = JSON.stringify(vehicleRef).slice(1, -1)
  return json.includes(encodedId) ? JSON.parse(json.replaceAll(encodedId, () => encodedRef)) : snapshot
}

async function loadBillingState(vehicleId, scope) {
  let billingState = await isVehicleBillingBlocked(vehicleId, scope)
  if (billingState.billingBlocked) {
    billingState = {
      ...billingState,
      overdueItems: await fetchOverdueItemsForVehicle(vehicleId, scope)
    }
  }
  return billingState
}

function billingScopeForSocket(ws) {
  if (ws.role === 'admin') return { customerId: ws.customerId }
  return { userId: ws.userId, customerId: ws.customerId }
}

async function loadLatestVehicleStatus(vehicleId) {
  const rows = await query(
    `SELECT status_json, updated_at,
            JSON_UNQUOTE(JSON_EXTRACT(status_json, '$.updatedAt')) AS reported_at
     FROM vehicle_status_latest
     WHERE vehicle_id = ?
     LIMIT 1`,
    [vehicleId]
  )
  const latest = rows[0]
  if (!latest) return { status: createOfflineStatus(vehicleId, '-'), reportedAt: '-' }
  const reportedAt = Number.isFinite(Date.parse(latest.reported_at)) ? latest.reported_at : latest.updated_at
  const status = isVehicleOnline(latest.updated_at)
    ? parseStatusJson(latest.status_json, { vehicleId, updatedAt: latest.updated_at })
    : null
  return { status: status || createOfflineStatus(vehicleId, latest.updated_at), reportedAt }
}

function createOfflineStatus(vehicleId, updatedAt) {
  return {
    vehicleId,
    connected: false,
    updatedAt,
    overall: { level: 'UNKNOWN', text: '\u8f66\u8f86\u79bb\u7ebf' }
  }
}

function defaultBillingMessage(billingBlocked, overdueCents) {
  if (!billingBlocked) return ''
  return `\u8f66\u8f86\u6b20\u8d39 \u00a5${formatMoney(overdueCents)}\uff0c\u5df2\u6682\u505c\u4f7f\u7528`
}
