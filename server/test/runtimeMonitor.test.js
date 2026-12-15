import assert from 'node:assert/strict'
import { EventEmitter } from 'node:events'
import { setImmediate } from 'node:timers/promises'
import test from 'node:test'
import { createJobScheduler } from '../src/jobs/jobScheduler.js'
import { createDatabaseReadiness, createRuntimeMonitor } from '../src/runtimeMonitor.js'

test('调度器跳过重叠运行，记录任务失败并在下一轮恢复', async () => {
  let resolveRun
  let calls = 0
  const logged = []
  const scheduler = createJobScheduler([{
    name: 'billing',
    run: async () => {
      calls += 1
      if (calls === 1) return new Promise((resolve) => { resolveRun = resolve })
      if (calls === 2) throw Object.assign(new Error('数据库暂时不可用'), { code: 'ECONNRESET' })
      return { paid: 1 }
    }
  }], { logError: (message) => logged.push(JSON.parse(message)) })

  const running = scheduler.run('billing')
  await scheduler.run('billing')
  assert.equal(calls, 1)
  assert.equal(scheduler.snapshot().billing.running, true)
  resolveRun({ busy: true })
  await running
  assert.equal(scheduler.snapshot().billing.lastRun.status, 'busy')
  assert.equal(scheduler.snapshot().billing.lastSuccessAt, null)
  await scheduler.run('billing')
  assert.equal(logged[0].code, 'ECONNRESET')
  assert.equal(scheduler.snapshot().billing.lastRun.status, 'error')
  await scheduler.run('billing')
  const state = scheduler.snapshot().billing
  assert.equal(state.lastRun.result.paid, 1)
  assert.ok(state.lastRun.durationMs >= 0)
  assert.ok(state.lastSuccessAt)
})

test('数据库就绪检查超时后仍只保留一个探测，完成后可恢复', async () => {
  let resolveProbe
  let calls = 0
  const check = createDatabaseReadiness(() => {
    calls += 1
    if (calls === 1) return new Promise((resolve) => { resolveProbe = resolve })
  }, 20)

  const running = check()
  assert.equal(check(), running)
  assert.equal(await running, false)
  assert.equal(await check(), false)
  assert.equal(calls, 1)
  resolveProbe()
  await setImmediate()
  assert.equal(await check(), true)
  assert.equal(calls, 2)
})

test('上报指标区分客户端错误、服务错误和连接中断', () => {
  const pool = new EventEmitter()
  const runtime = createRuntimeMonitor(pool, 10)
  for (const [statusCode, writableFinished] of [[200, true], [400, true], [500, true], [200, false]]) {
    const response = Object.assign(new EventEmitter(), { statusCode, writableFinished })
    runtime.observeStatusReport({}, response, () => {})
    response.emit('close')
  }
  pool.emit('connection')
  pool.emit('enqueue')

  const { report, databasePool } = runtime.collect()
  assert.equal(report.requests, 4)
  assert.equal(report.rejected, 1)
  assert.equal(report.failed, 1)
  assert.equal(report.aborted, 1)
  assert.equal(report.errorRate, 0.75)
  assert.ok(report.p95Ms > 0)
  assert.deepEqual(databasePool, { connectionLimit: 10, connectionsOpened: 1, queuedAcquisitions: 1 })
  assert.equal(runtime.collect().report.requests, 0)
})
