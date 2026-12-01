import {
  createCipheriv,
  createDecipheriv,
  createHash,
  randomBytes,
  timingSafeEqual
} from 'node:crypto'

const RANDOM_PREFIX_LENGTH = 16
const LENGTH_FIELD_SIZE = 4
const PKCS7_BLOCK_SIZE = 32

export function buildWechatSignature(...parts) {
  return createHash('sha1')
    .update(parts.map((part) => String(part || '')).sort().join(''))
    .digest('hex')
}

export function verifyWechatSignature(signature, ...parts) {
  const actual = String(signature || '').toLowerCase()
  const expected = buildWechatSignature(...parts)
  if (actual.length !== expected.length) return false
  return timingSafeEqual(Buffer.from(actual), Buffer.from(expected))
}

export function decryptWechatMessage(encrypted, encodingAesKey, expectedAppId) {
  const aesKey = decodeAesKey(encodingAesKey)
  const encryptedBuffer = Buffer.from(normalizeBase64(encrypted), 'base64')
  if (encryptedBuffer.length === 0 || encryptedBuffer.length % 16 !== 0) {
    throw new Error('微信消息密文格式不正确')
  }

  const decipher = createDecipheriv('aes-256-cbc', aesKey, aesKey.subarray(0, 16))
  decipher.setAutoPadding(false)
  const decrypted = Buffer.concat([decipher.update(encryptedBuffer), decipher.final()])
  const plain = removePkcs7Padding(decrypted)
  if (plain.length < RANDOM_PREFIX_LENGTH + LENGTH_FIELD_SIZE) {
    throw new Error('微信消息明文长度不正确')
  }

  const messageLength = plain.readUInt32BE(RANDOM_PREFIX_LENGTH)
  const messageStart = RANDOM_PREFIX_LENGTH + LENGTH_FIELD_SIZE
  const messageEnd = messageStart + messageLength
  if (messageEnd > plain.length) throw new Error('微信消息长度字段不正确')

  const message = plain.subarray(messageStart, messageEnd).toString('utf8')
  const appId = plain.subarray(messageEnd).toString('utf8')
  if (appId !== expectedAppId) throw new Error('微信消息 AppID 校验失败')
  return message
}

export function encryptWechatMessage(message, encodingAesKey, appId, randomPrefix = randomBytes(16)) {
  const aesKey = decodeAesKey(encodingAesKey)
  const messageBuffer = Buffer.from(String(message), 'utf8')
  const lengthBuffer = Buffer.alloc(LENGTH_FIELD_SIZE)
  lengthBuffer.writeUInt32BE(messageBuffer.length)
  const plain = Buffer.concat([
    normalizeRandomPrefix(randomPrefix),
    lengthBuffer,
    messageBuffer,
    Buffer.from(String(appId), 'utf8')
  ])
  const padded = addPkcs7Padding(plain)
  const cipher = createCipheriv('aes-256-cbc', aesKey, aesKey.subarray(0, 16))
  cipher.setAutoPadding(false)
  return Buffer.concat([cipher.update(padded), cipher.final()]).toString('base64')
}

function decodeAesKey(encodingAesKey) {
  const value = String(encodingAesKey || '').trim()
  const key = Buffer.from(normalizeBase64(value), 'base64')
  if (key.length !== 32) throw new Error('微信消息 EncodingAESKey 必须解码为 32 字节')
  return key
}

function normalizeBase64(value) {
  const text = String(value || '').trim().replace(/ /g, '+')
  const padding = (4 - (text.length % 4)) % 4
  return text + '='.repeat(padding)
}

function normalizeRandomPrefix(value) {
  const buffer = Buffer.isBuffer(value) ? value : Buffer.from(value)
  if (buffer.length !== RANDOM_PREFIX_LENGTH) {
    throw new Error('微信消息随机前缀必须为 16 字节')
  }
  return buffer
}

function addPkcs7Padding(buffer) {
  let padding = PKCS7_BLOCK_SIZE - (buffer.length % PKCS7_BLOCK_SIZE)
  if (padding === 0) padding = PKCS7_BLOCK_SIZE
  return Buffer.concat([buffer, Buffer.alloc(padding, padding)])
}

function removePkcs7Padding(buffer) {
  const padding = buffer[buffer.length - 1]
  if (padding < 1 || padding > PKCS7_BLOCK_SIZE || padding > buffer.length) {
    throw new Error('微信消息 PKCS#7 填充不正确')
  }
  for (let index = buffer.length - padding; index < buffer.length; index += 1) {
    if (buffer[index] !== padding) throw new Error('微信消息 PKCS#7 填充不正确')
  }
  return buffer.subarray(0, buffer.length - padding)
}
