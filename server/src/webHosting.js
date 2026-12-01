import { existsSync } from 'node:fs'
import path from 'node:path'
import { Router, static as serveStatic } from 'express'
import { fileURLToPath } from 'node:url'

const defaultDist = fileURLToPath(new URL('../../apps/picker-app/unpackage/dist/build/h5/', import.meta.url))

export function createWebHosting(distDir = '') {
  const router = Router()
  const root = distDir ? path.resolve(distDir) : defaultDist
  const index = path.join(root, 'index.html')
  const hasWebBuild = existsSync(index)

  router.get('/', (req, res) => {
    if (hasWebBuild) {
      res.vary('Accept')
      const accept = req.get('accept') || ''
      if (/(?:^|,)\s*text\/html\s*(?:;|,|$)/i.test(accept) && req.accepts('html')) {
        return res.sendFile(index, { headers: { 'Cache-Control': 'no-cache' } })
      }
    }

    res.json({
      name: 'Picker Status Server',
      ok: true,
      health: '/health'
    })
  })

  if (hasWebBuild) router.use(serveStatic(root, { index: false }))
  return router
}
