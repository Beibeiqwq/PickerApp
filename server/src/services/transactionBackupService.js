import { randomUUID } from 'node:crypto'
import { mkdir, rename, rm, writeFile } from 'node:fs/promises'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const backupDir = fileURLToPath(new URL('../../uploads/transaction-backups/', import.meta.url))

export async function createTransactionBackup({ customerId, userId = '', records }) {
  const createdAt = new Date().toISOString()
  const fileName = `${createdAt.replace(/[^0-9]/g, '').slice(0, 14)}-${randomUUID()}.json`
  const filePath = path.join(backupDir, fileName)
  const temporaryPath = `${filePath}.part`
  const payload = JSON.stringify({
    version: 1,
    type: 'account_transactions',
    customerId,
    userId: userId || null,
    createdAt,
    recordCount: records.length,
    records
  }, null, 2)

  await mkdir(backupDir, { recursive: true, mode: 0o700 })
  try {
    await writeFile(temporaryPath, payload, { encoding: 'utf8', mode: 0o600 })
    await rename(temporaryPath, filePath)
  } catch (error) {
    await rm(temporaryPath, { force: true })
    throw error
  }

  return {
    fileName,
    recordCount: records.length,
    createdAt
  }
}
