export const VEHICLE_ONLINE_WINDOW_MS = 30_000

export function isVehicleOnline(updatedAt, now = Date.now()) {
  return vehicleOnlineRemainingMs(updatedAt, now) > 0
}

export function vehicleOnlineRemainingMs(updatedAt, now = Date.now()) {
  const age = now - new Date(updatedAt).getTime()
  if (!updatedAt || !Number.isFinite(age)) return 0
  return Math.max(0, VEHICLE_ONLINE_WINDOW_MS - Math.max(0, age))
}
