import mysql from 'mysql2/promise'
import { config } from '../config.js'
import { runAppPushScan } from '../services/appPushService.js'
import { runLeaseNotificationScan, runOfflineVehicleScan } from '../services/automaticMessageService.js'
import { runScheduledBilling } from '../services/billingService.js'
import { runWechatPushScan } from '../services/wechatPushService.js'
import { publishVehicleStatusSnapshots } from '../ws/statusHub.js'
import { withDatabaseLock } from './databaseLock.js'
import { createJobScheduler } from './jobScheduler.js'

export function startBackgroundJobs() {
  // Advisory locks hold a connection while a job uses the main pool.
  const lockPool = mysql.createPool({ ...config.mysql, connectionLimit: 4 })
  const schedule = createJobScheduler([
    {
      name: 'billing',
      intervalMs: 60_000,
      run: () => withDatabaseLock(lockPool, 'picker-billing', runBilling)
    },
    {
      name: 'vehicleOffline',
      intervalMs: 15_000,
      run: () => withDatabaseLock(lockPool, 'picker-vehicle-offline', () => runOfflineVehicleScan())
    },
    {
      name: 'leaseNotifications',
      intervalMs: 3_600_000,
      runOnStart: true,
      run: () => withDatabaseLock(lockPool, 'picker-lease-notifications', () => runLeaseNotificationScan())
    },
    {
      name: 'wechatPush',
      intervalMs: 5_000,
      runOnStart: true,
      enabled: Boolean(config.wechat.appId && config.wechat.appSecret),
      run: () => withDatabaseLock(lockPool, 'picker-wechat-push', () => runWechatPushScan())
    },
    {
      name: 'appPush',
      intervalMs: 5_000,
      runOnStart: true,
      enabled: Boolean(config.appPush.webhookUrl),
      run: runAppPushScan
    }
  ])
  schedule.start()
  return schedule
}

async function runBilling() {
  const { paid, overdue, skipped, vehicleIds } = await runScheduledBilling()
  if (!skipped) await publishVehicleStatusSnapshots(vehicleIds)
  return { paid, overdue, skipped }
}
