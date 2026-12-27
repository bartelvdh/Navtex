async function getJson(path) {
  const response = await fetch(path, { cache: 'no-store' })

  if (!response.ok) {
    throw new Error(`Request failed (${response.status} ${response.statusText})`)
  }

  return response.json()
}

export async function fetchMessages() {
  const messages = await getJson('/messagelist')

  if (!Array.isArray(messages)) {
    throw new Error('The message list response was not a JSON array.')
  }

  return messages
}

export async function fetchGps() {
  const gps = await getJson('/api/gps')
  const hasPosition = gps?.lat !== undefined || gps?.lon !== undefined
  const hasSatelliteData = gps?.used !== undefined || gps?.visible !== undefined
  const validPosition =
    !hasPosition ||
    (typeof gps.lat === 'number' &&
      Number.isFinite(gps.lat) &&
      gps.lat >= -90 &&
      gps.lat <= 90 &&
      typeof gps.lon === 'number' &&
      Number.isFinite(gps.lon) &&
      gps.lon >= -180 &&
      gps.lon <= 180)
  const validSatelliteData =
    !hasSatelliteData ||
    (Number.isInteger(gps.used) &&
      gps.used >= 0 &&
      Number.isInteger(gps.visible) &&
      gps.visible >= 0)

  if (
    typeof gps !== 'object' ||
    gps === null ||
    Array.isArray(gps) ||
    typeof gps.enabled !== 'boolean' ||
    typeof gps.connected !== 'boolean' ||
    !validPosition ||
    !validSatelliteData
  ) {
    throw new Error('The GPS response has an unexpected format.')
  }

  return gps
}

export async function fetchStations() {
  const stations = await getJson('/api/stations')

  if (
    !Array.isArray(stations) ||
    stations.some(
      (station) =>
        typeof station !== 'object' ||
        station === null ||
        Array.isArray(station) ||
        typeof station.freq !== 'number' ||
        !Number.isFinite(station.freq) ||
        typeof station.ID !== 'string' ||
        station.ID.length === 0 ||
        typeof station.Range !== 'number' ||
        !Number.isFinite(station.Range) ||
        station.Range < 0 ||
        typeof station.Lat !== 'string' ||
        typeof station.Lon !== 'string',
    )
  ) {
    throw new Error('The station list response has an unexpected format.')
  }

  return stations
}

export async function fetchInRangeStations(latitude, longitude) {
  const query = new URLSearchParams({
    lat: String(latitude),
    lon: String(longitude),
  })
  const ranges = await getJson(`/api/stations/in-range?${query}`)
  const isValidStationList = (stations) =>
    Array.isArray(stations) &&
    stations.every(
      (station) =>
        typeof station === 'object' &&
        station !== null &&
        !Array.isArray(station) &&
        typeof station.id === 'string' &&
        station.id.length === 1 &&
        'ABCDEFGHIJKLMNOPQRSTUVWX'.includes(station.id) &&
        typeof station.name === 'string' &&
        typeof station.distance === 'number' &&
        Number.isFinite(station.distance) &&
        station.distance >= 0,
    ) &&
    new Set(stations.map(({ id }) => id)).size === stations.length

  if (
    typeof ranges !== 'object' ||
    ranges === null ||
    Array.isArray(ranges) ||
    !isValidStationList(ranges['518']) ||
    !isValidStationList(ranges['490'])
  ) {
    throw new Error('The in-range station response has an unexpected format.')
  }

  return ranges
}

export async function fetchMessageText(id) {
  const result = await getJson(`/messagetext/${encodeURIComponent(id)}`)

  if (typeof result.message !== 'string') {
    throw new Error('The message response did not contain message text.')
  }

  return result.message
}

export async function fetchConfig() {
  const config = await getJson('/config')

  if (
    !Array.isArray(config) ||
    config.some(
      (item) =>
        typeof item.tag !== 'string' || typeof item.value !== 'string',
    )
  ) {
    throw new Error('The configuration response has an unexpected format.')
  }

  return config
}

export async function fetchDevices() {
  const devices = await getJson('/devices')

  if (
    !Array.isArray(devices) ||
    devices.some(
      (device) =>
        typeof device.brand !== 'string' ||
        typeof device.type !== 'string' ||
        typeof device.serial !== 'string',
    )
  ) {
    throw new Error('The receiver device response has an unexpected format.')
  }

  return devices
}

export async function saveConfig(tag, value) {
  const query = new URLSearchParams({ tag, value })
  const path = `/saveconfig?${query.toString()}`
  const response = await fetch(path, { cache: 'no-store' })

  if (!response.ok) {
    throw new Error(`Saving configuration failed (${response.status} ${response.statusText})`)
  }
}
