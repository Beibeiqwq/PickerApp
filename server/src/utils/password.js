import { randomBytes, scrypt, scryptSync, timingSafeEqual } from 'node:crypto'
import { promisify } from 'node:util'

const KEY_LENGTH = 64
const scryptAsync = promisify(scrypt)

export function createPasswordHash(password) {
  const salt = randomBytes(16).toString('hex')
  const hash = scryptSync(String(password), salt, KEY_LENGTH).toString('hex')
  return `scrypt$${salt}$${hash}`
}

export function verifyPassword(password, storedHash) {
  const [scheme, salt, hash] = String(storedHash || '').split('$')
  if (scheme !== 'scrypt' || !salt || !hash) return false

  const expected = Buffer.from(hash, 'hex')
  const actual = scryptSync(String(password), salt, KEY_LENGTH)
  return expected.length === actual.length && timingSafeEqual(expected, actual)
}

export async function verifyPasswordAsync(password, storedHash) {
  const [scheme, salt, hash] = String(storedHash || '').split('$')
  if (scheme !== 'scrypt' || !salt || !hash) return false

  const expected = Buffer.from(hash, 'hex')
  if (expected.length !== KEY_LENGTH) return false
  const actual = await scryptAsync(String(password), salt, KEY_LENGTH)
  return timingSafeEqual(expected, actual)
}

export function createPlainSecret() {
  return randomBytes(24).toString('base64url')
}
