export function isAdminVehicleAbnormal(vehicle) {
  return vehicle.online && ['WARN', 'ERROR'].includes(vehicle.overallLevel)
}

export function adminVehicleStats(vehicles) {
  const online = vehicles.filter((vehicle) => vehicle.online).length
  return {
    total: vehicles.length,
    online,
    offline: vehicles.length - online,
    abnormal: vehicles.filter(isAdminVehicleAbnormal).length
  }
}
