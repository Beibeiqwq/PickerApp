const LOCK_NAME = "SHA2(CONCAT(DATABASE(), ':', ?), 256)"

export async function withDatabaseLock(pool, name, run, busyResult = { busy: true }) {
  const connection = await pool.getConnection()
  let reusable = false
  try {
    const [[row]] = await connection.execute(
      `SELECT GET_LOCK(${LOCK_NAME}, 0) AS acquired`, [name]
    )
    if (row.acquired === 0) {
      reusable = true
      return busyResult
    }
    if (row.acquired !== 1) throw new Error('无法获取任务数据库锁')

    try {
      return await run(async (sql, params = []) => {
        const [rows] = await connection.execute(sql, params)
        return rows
      })
    } finally {
      const [[lock]] = await connection.execute(
        `SELECT RELEASE_LOCK(${LOCK_NAME}) AS released`, [name]
      )
      reusable = lock.released === 1
      if (!reusable) throw new Error('任务数据库锁已丢失')
    }
  } finally {
    if (reusable) connection.release()
    else connection.destroy()
  }
}
