import { randomUUID } from 'node:crypto'
import { mkdir, writeFile } from 'node:fs/promises'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import { Router } from 'express'
import { authenticate } from '../middleware/auth.js'
import { asyncHandler } from '../utils/asyncHandler.js'
import { httpError } from '../utils/httpError.js'

const router = Router()
const uploadDir = fileURLToPath(new URL('../../uploads/henhouses/', import.meta.url))
const maxFileSize = 5 * 1024 * 1024
const maxBodySize = maxFileSize + 128 * 1024
const imageTypes = new Map([
  ['image/jpeg', '.jpg'],
  ['image/png', '.png'],
  ['image/webp', '.webp'],
  ['image/gif', '.gif']
])

router.use(authenticate)

router.post('/henhouse-image', asyncHandler(async (req, res) => {
  const boundary = getMultipartBoundary(req.headers['content-type'] || '')
  if (!boundary) throw httpError(400, '请上传 multipart/form-data 图片文件')

  const body = await readRequestBody(req)
  const file = parseMultipartFile(body, boundary, 'file')
  if (!file || file.data.length === 0) throw httpError(400, '请选择要上传的图片')
  if (file.data.length > maxFileSize) throw httpError(413, '图片不能超过 5MB')

  const contentType = file.contentType.toLowerCase()
  const ext = imageTypes.get(contentType)
  if (!ext) throw httpError(400, '仅支持 jpg、png、webp、gif 图片')

  await mkdir(uploadDir, { recursive: true })
  const fileName = `${Date.now()}-${randomUUID()}${ext}`
  await writeFile(path.join(uploadDir, fileName), file.data)

  const relativeUrl = `/api/uploads-static/henhouses/${fileName}`
  res.status(201).json({
    url: buildPublicUrl(req, relativeUrl),
    relativeUrl
  })
}))

function getMultipartBoundary(contentType) {
  const match = contentType.match(/multipart\/form-data;\s*boundary=(?:"([^"]+)"|([^;]+))/i)
  return match ? (match[1] || match[2] || '').trim() : ''
}

function readRequestBody(req) {
  return new Promise((resolve, reject) => {
    const chunks = []
    let total = 0
    let done = false

    req.on('data', (chunk) => {
      if (done) return
      total += chunk.length
      if (total > maxBodySize) {
        done = true
        reject(httpError(413, '图片不能超过 5MB'))
        req.destroy()
        return
      }
      chunks.push(chunk)
    })

    req.on('end', () => {
      if (!done) resolve(Buffer.concat(chunks, total))
    })
    req.on('error', (error) => {
      if (!done) reject(error)
    })
  })
}

function parseMultipartFile(body, boundary, fieldName) {
  const boundaryBuffer = Buffer.from(`--${boundary}`)
  let cursor = 0

  while (cursor < body.length) {
    const start = body.indexOf(boundaryBuffer, cursor)
    if (start < 0) break

    let partStart = start + boundaryBuffer.length
    if (body.subarray(partStart, partStart + 2).toString() === '--') break
    if (body[partStart] === 13 && body[partStart + 1] === 10) partStart += 2

    const next = body.indexOf(boundaryBuffer, partStart)
    if (next < 0) break

    let part = body.subarray(partStart, next)
    if (part[part.length - 2] === 13 && part[part.length - 1] === 10) {
      part = part.subarray(0, part.length - 2)
    }

    const headerEnd = part.indexOf(Buffer.from('\r\n\r\n'))
    if (headerEnd > 0) {
      const headers = part.subarray(0, headerEnd).toString('utf8')
      const data = part.subarray(headerEnd + 4)
      const disposition = headers.match(/content-disposition:\s*([^\r\n]+)/i)?.[1] || ''
      const name = disposition.match(/name="([^"]+)"/i)?.[1] || ''
      const filename = disposition.match(/filename="([^"]*)"/i)?.[1] || ''
      if (name === fieldName && filename) {
        return {
          filename,
          contentType: headers.match(/content-type:\s*([^\r\n]+)/i)?.[1]?.trim() || '',
          data
        }
      }
    }

    cursor = next
  }

  return null
}

function buildPublicUrl(req, relativeUrl) {
  const forwardedProto = String(req.headers['x-forwarded-proto'] || '').split(',')[0].trim()
  const forwardedHost = String(req.headers['x-forwarded-host'] || '').split(',')[0].trim()
  const protocol = forwardedProto || req.protocol || 'http'
  const host = forwardedHost || req.get('host')
  return host ? `${protocol}://${host}${relativeUrl}` : relativeUrl
}

export default router
