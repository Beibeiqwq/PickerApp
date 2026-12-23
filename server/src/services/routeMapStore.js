import { createHash, randomUUID } from 'node:crypto'
import { mkdir, readFile, rename, rm, writeFile } from 'node:fs/promises'
import { join } from 'node:path'
import { fileURLToPath } from 'node:url'
import { isDeepStrictEqual } from 'node:util'
import { assertMapId } from '../utils/routeMapContract.js'
import { httpError } from '../utils/httpError.js'

// Persists across releases via the existing uploads symlink. Static serving excludes dot directories.
const defaultRoot = fileURLToPath(new URL('../../uploads/.route-maps/', import.meta.url))

export function createRouteMapStore(root = defaultRoot) {
  const recordPath = (vehicleId) => join(root, createHash('sha256').update(vehicleId).digest('hex'))

  async function read(vehicleId) {
    let record
    try {
      record = await readFile(recordPath(vehicleId))
    } catch (error) {
      if (error.code === 'ENOENT') return null
      throw error
    }
    const imageOffset = 4 + record.readUInt32BE()
    if (imageOffset >= record.length) throw new Error('车辆地图资源损坏')
    return { map: JSON.parse(record.toString('utf8', 4, imageOffset)), png: record.subarray(imageOffset) }
  }

  return {
    // Called under the same vehicle row lock used by status report and key changes.
    async put(vehicleId, metadata, png) {
      const map = { ...metadata, image: { mime_type: 'image/png', resource_ref: 'image' } }
      const before = await read(vehicleId)
      if (before?.map.map_id === map.map_id) {
        if (!isDeepStrictEqual(before.map, map) || !before.png.equals(png)) throw httpError(409, '地图内容已变化，请使用新的 map_id')
        return
      }
      await mkdir(root, { recursive: true, mode: 0o700 })
      const target = recordPath(vehicleId)
      const temp = join(root, randomUUID() + '.tmp')
      const json = Buffer.from(JSON.stringify(map))
      const length = Buffer.alloc(4)
      length.writeUInt32BE(json.length)
      try {
        await writeFile(temp, Buffer.concat([length, json, png]), { mode: 0o600, flag: 'wx' })
        await rename(temp, target)
      } finally {
        await rm(temp, { force: true })
      }
    },
    async get(vehicleId, mapId) {
      assertMapId(mapId)
      const record = await read(vehicleId)
      if (record?.map.map_id !== mapId) throw httpError(404, '该车辆的地图版本不存在')
      return record
    }
  }
}

export const routeMapStore = createRouteMapStore()
