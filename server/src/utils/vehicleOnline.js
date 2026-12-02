const ONLINE_WINDOW_MS = 15_000

export function isVehicleOnline(updatedAt, now = Date.now()) {
  return Boolean(updatedAt) && now - new Date(updatedAt).getTime() < ONLINE_WINDOW_MS
}
