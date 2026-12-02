import { randomBytes, randomUUID } from 'node:crypto'

export function newId() {
  return randomUUID()
}

export function newVehiclePublicId() {
  return 'v_' + randomBytes(16).toString('hex')
}

export function newVehicleBindingCode() {
  return randomBytes(12).toString('hex')
}
