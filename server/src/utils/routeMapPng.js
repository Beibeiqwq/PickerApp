import { deflateSync } from 'node:zlib'
import { httpError } from './httpError.js'
import { MAX_MAP_PIXELS } from './routeMapContract.js'

function invalidPgm() {
  return httpError(400, '地图图片必须是与地图尺寸一致的 8 位 P5 PGM')
}

function pgmPixels(base64, { width, height }) {
  if (base64.length > Math.ceil((MAX_MAP_PIXELS + 4096) / 3) * 4) {
    throw httpError(413, '地图图片超过限制')
  }
  const file = Buffer.from(base64, 'base64')
  if (file.toString('base64') !== base64) throw invalidPgm()
  const whitespace = (byte) => byte === 32 || (byte >= 9 && byte <= 13)
  const limit = Math.min(file.length, 4096)
  let offset = 0
  function token() {
    while (offset < limit) {
      if (file[offset] === 35) {
        while (offset < limit && file[offset] !== 10 && file[offset] !== 13) offset += 1
      } else if (whitespace(file[offset])) offset += 1
      else break
    }
    const start = offset
    while (offset < limit && !whitespace(file[offset]) && file[offset] !== 35) offset += 1
    return file.toString('ascii', start, offset)
  }
  if (token() !== 'P5' || Number(token()) !== width || Number(token()) !== height || token() !== '255') throw invalidPgm()
  if (offset >= limit || !whitespace(file[offset])) throw invalidPgm()
  const pixels = file.subarray(offset + (file[offset] === 13 && file[offset + 1] === 10 && file.length - offset === width * height + 2 ? 2 : 1))
  if (pixels.length !== width * height) throw invalidPgm()
  return pixels
}

// PNG checksums detect accidental corruption of the image chunks.
const crcTable = Uint32Array.from({ length: 256 }, (_, n) => {
  for (let i = 0; i < 8; i += 1) n = (n >>> 1) ^ (n & 1 ? 0xedb88320 : 0)
  return n >>> 0
})

function chunk(type, data = Buffer.alloc(0)) {
  const output = Buffer.alloc(data.length + 12)
  output.writeUInt32BE(data.length)
  output.write(type, 4)
  data.copy(output, 8)
  let crc = 0xffffffff
  for (const byte of output.subarray(4, output.length - 4)) crc = crcTable[(crc ^ byte) & 255] ^ (crc >>> 8)
  output.writeUInt32BE((crc ^ 0xffffffff) >>> 0, output.length - 4)
  return output
}

export function routeMapPng(base64, size) {
  const { width, height } = size
  const pixels = pgmPixels(base64, size)
  const header = Buffer.alloc(13)
  header.writeUInt32BE(width)
  header.writeUInt32BE(height, 4)
  header[8] = 8 // 8-bit grayscale
  const rows = Buffer.alloc((width + 1) * height)
  for (let row = 0; row < height; row += 1) pixels.copy(rows, row * (width + 1) + 1, row * width, (row + 1) * width)
  return Buffer.concat([
    Buffer.from('89504e470d0a1a0a', 'hex'), chunk('IHDR', header),
    chunk('IDAT', deflateSync(rows, { level: 1 })), chunk('IEND')
  ])
}
