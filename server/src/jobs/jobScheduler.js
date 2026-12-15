import { performance } from 'node:perf_hooks'

export function createJobScheduler(definitions, { logError = console.error } = {}) {
  const jobs = new Map(definitions.map((definition) => [
    definition.name,
    {
      definition,
      timer: null,
      running: false,
      lastRun: null,
      lastSuccessAt: null
    }
  ]))

  async function run(name) {
    const job = jobs.get(name)
    if (job.definition.enabled === false || job.running) return
    job.running = true
    const start = performance.now()
    const startedAt = new Date().toISOString()
    try {
      const result = await job.definition.run()
      const status = result?.busy ? 'busy' : 'ok'
      job.lastRun = { status, startedAt, durationMs: Math.round(performance.now() - start), result }
      if (status === 'ok') job.lastSuccessAt = new Date().toISOString()
    } catch (error) {
      const code = error.code || error.name
      job.lastRun = { status: 'error', startedAt, durationMs: Math.round(performance.now() - start), code }
      logError(JSON.stringify({ event: 'background_job_error', job: name, ...job.lastRun }))
    } finally {
      job.running = false
    }
  }

  function start() {
    for (const [name, job] of jobs) {
      if (job.definition.enabled === false || job.timer) continue
      job.timer = setInterval(() => void run(name), job.definition.intervalMs)
      if (job.definition.runOnStart) void run(name)
    }
  }

  function snapshot() {
    return Object.fromEntries([...jobs].map(([name, job]) => [
      name,
      {
        enabled: job.definition.enabled !== false,
        running: job.running,
        lastRun: job.lastRun,
        lastSuccessAt: job.lastSuccessAt
      }
    ]))
  }

  return { run, start, snapshot }
}
