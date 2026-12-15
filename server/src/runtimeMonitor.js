import { createHistogram, performance } from 'node:perf_hooks'

const READY_TIMEOUT_MS = 1500
const LOG_INTERVAL_MS = 60_000

export function createDatabaseReadiness(probe, timeoutMs = READY_TIMEOUT_MS) {
  let current
  return () => {
    if (current) return current

    let timer
    const deadline = new Promise((resolve) => {
      timer = setTimeout(() => resolve(false), timeoutMs)
    })
    // Keep at most one probe queued even when the HTTP deadline expires.
    const check = Promise.resolve().then(probe).then(() => true, () => false).finally(() => {
      clearTimeout(timer)
      current = null
    })
    current = Promise.race([check, deadline])
    return current
  }
}

export function createRuntimeMonitor(pool, connectionLimit) {
  const checkDatabaseReady = createDatabaseReadiness(
    () => pool.query({ sql: 'SELECT 1', timeout: READY_TIMEOUT_MS })
  )
  const durations = createHistogram()
  let rejected = 0
  let failed = 0
  let aborted = 0
  let connectionsOpened = 0
  let queuedAcquisitions = 0
  pool.on('connection', () => { connectionsOpened += 1 })
  pool.on('enqueue', () => { queuedAcquisitions += 1 })

  function observeStatusReport(req, res, next) {
    const start = performance.now()
    function record() {
      durations.record(Math.max(1, Math.round((performance.now() - start) * 1000)))
      if (!res.writableFinished) aborted += 1
      else if (res.statusCode >= 500) failed += 1
      else if (res.statusCode >= 400) rejected += 1
    }
    res.once('close', record)
    next()
  }

  function collect() {
    const requests = durations.count
    const report = {
      requests,
      rejected,
      failed,
      aborted,
      errorRate: requests ? Number(((rejected + failed + aborted) / requests).toFixed(4)) : 0,
      p95Ms: requests ? durations.percentile(95) / 1000 : null
    }
    const databasePool = { connectionLimit, connectionsOpened, queuedAcquisitions }
    durations.reset()
    rejected = 0
    failed = 0
    aborted = 0
    connectionsOpened = 0
    queuedAcquisitions = 0
    return { report, databasePool }
  }

  function startLogging(scheduler) {
    setInterval(async () => {
      const ready = await checkDatabaseReady()
      console.log(JSON.stringify({
        event: 'runtime_metrics',
        at: new Date().toISOString(),
        windowMs: LOG_INTERVAL_MS,
        ready,
        ...collect(),
        jobs: scheduler.snapshot()
      }))
    }, LOG_INTERVAL_MS).unref()
  }

  return { checkDatabaseReady, observeStatusReport, collect, startLogging }
}
