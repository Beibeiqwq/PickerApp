import assert from 'node:assert/strict'
import { once } from 'node:events'
import { mkdtemp, rm, rmdir, writeFile } from 'node:fs/promises'
import http from 'node:http'
import os from 'node:os'
import path from 'node:path'
import test from 'node:test'
import express from 'express'
import { createWebHosting } from '../src/webHosting.js'

test('serves the Web build for HTML and preserves the server JSON response at root', async (t) => {
  const root = await mkdtemp(path.join(os.tmpdir(), 'picker-web-test-'))
  t.after(async () => {
    await rm(path.join(root, 'index.html'))
    await rm(path.join(root, 'asset.js'))
    await rmdir(root)
  })
  await writeFile(path.join(root, 'index.html'), '<!doctype html><title>Picker test</title>')
  await writeFile(path.join(root, 'asset.js'), 'export const test = true')
  const app = express()
  app.get('/health', (req, res) => res.json({ ok: true }))
  app.use(createWebHosting(root))
  const server = http.createServer(app).listen(0, '127.0.0.1')
  await once(server, 'listening')
  t.after(() => new Promise((resolve) => server.close(resolve)))
  const url = `http://127.0.0.1:${server.address().port}`

  const html = await fetch(url, { headers: { Accept: 'text/html' } })
  assert.match(await html.text(), /<title>Picker test<\/title>/)
  assert.equal(html.headers.get('vary'), 'Accept')
  assert.equal(html.headers.get('cache-control'), 'no-cache')
  assert.deepEqual(await (await fetch(url)).json(), { name: 'Picker Status Server', ok: true, health: '/health' })
  assert.deepEqual(await (await fetch(`${url}/health`)).json(), { ok: true })
  assert.equal(await (await fetch(`${url}/asset.js`)).text(), 'export const test = true')
  assert.equal((await fetch(`${url}/api/missing`, { headers: { Accept: 'text/html' } })).status, 404)
})
