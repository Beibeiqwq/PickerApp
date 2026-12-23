import { Router, json } from 'express'
import { withTransaction } from '../db.js'
import { authenticate, requireVehicleAccess } from '../middleware/auth.js'
import { routeMapStore } from '../services/routeMapStore.js'
import { createConnectionExecutor } from '../services/messageService.js'
import { authenticateVehicleReport, lockReportingVehicle } from '../services/vehicleReportAuth.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { MAP_BODY_LIMIT, validateMapUpload } from '../utils/routeMapContract.js'
import { routeMapPng } from '../utils/routeMapPng.js'
import { httpError } from '../utils/httpError.js'

export function createRouteMapUploadRouter(store = routeMapStore) {
  const router = Router()
  router.post('/route-map', json({ limit: MAP_BODY_LIMIT, inflate: false }), asyncHandler(async (req, res) => {
    const { vehicleId, authKey, map } = req.body || {}
    const hash = await authenticateVehicleReport({ vehicleId, authKey })
    const { meta, image } = validateMapUpload(map)
    const png = routeMapPng(image.data_base64, meta)
    await withTransaction(async (connection) => {
      const vehicle = await lockReportingVehicle(createConnectionExecutor(connection), vehicleId, hash)
      if (vehicle.status !== 'active') throw httpError(403, '车辆未启用')
      await store.put(vehicle.id, meta, png)
    })
    res.json({ success: true, map_id: meta.map_id })
  }))
  return router
}

export function createRouteMapReadRouter(store = routeMapStore) {
  const router = Router()
  router.use('/:vehicleId/route-maps/:mapId', (req, res, next) => {
    res.set('Cache-Control', 'private, no-store')
    next()
  }, authenticate, requireVehicleAccess)
  router.get('/:vehicleId/route-maps/:mapId', asyncHandler(async (req, res) => {
    res.json((await store.get(req.vehicleId, req.params.mapId)).map)
  }))
  router.get('/:vehicleId/route-maps/:mapId/image', asyncHandler(async (req, res) => {
    const { png } = await store.get(req.vehicleId, req.params.mapId)
    res.set('X-Content-Type-Options', 'nosniff').type('image/png').send(png)
  }))
  return router
}
