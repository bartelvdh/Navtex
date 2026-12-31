function toRadians(degrees) {
  return (degrees * Math.PI) / 180
}

function normalizeDegrees(degrees) {
  return ((degrees % 360) + 360) % 360
}

export function getAutomaticDisplayMode(latitude, longitude, date) {
  if (
    !Number.isFinite(latitude) ||
    latitude < -90 ||
    latitude > 90 ||
    !Number.isFinite(longitude) ||
    longitude < -180 ||
    longitude > 180 ||
    !(date instanceof Date) ||
    !Number.isFinite(date.getTime())
  ) {
    throw new RangeError('A valid date and GPS position are required.')
  }

  const julianDate = date.getTime() / 86400000 + 2440587.5
  const daysSinceJ2000 = julianDate - 2451545
  const meanLongitude = normalizeDegrees(280.46 + 0.9856474 * daysSinceJ2000)
  const meanAnomaly = toRadians(
    normalizeDegrees(357.528 + 0.9856003 * daysSinceJ2000),
  )
  const eclipticLongitude = toRadians(
    normalizeDegrees(
      meanLongitude +
        1.915 * Math.sin(meanAnomaly) +
        0.02 * Math.sin(2 * meanAnomaly),
    ),
  )
  const obliquity = toRadians(23.439 - 0.0000004 * daysSinceJ2000)
  const declination = Math.asin(
    Math.sin(obliquity) * Math.sin(eclipticLongitude),
  )
  const rightAscension = Math.atan2(
    Math.cos(obliquity) * Math.sin(eclipticLongitude),
    Math.cos(eclipticLongitude),
  )
  const siderealTime = normalizeDegrees(
    280.46061837 + 360.98564736629 * daysSinceJ2000 + longitude,
  )
  const hourAngle = toRadians(
    ((siderealTime - (rightAscension * 180) / Math.PI + 540) % 360) - 180,
  )
  const latitudeRadians = toRadians(latitude)
  const sineAltitude =
    Math.sin(latitudeRadians) * Math.sin(declination) +
      Math.cos(latitudeRadians) *
        Math.cos(declination) *
        Math.cos(hourAngle)
  const solarAltitude = Math.asin(Math.max(-1, Math.min(1, sineAltitude)))
  const altitudeDegrees = (solarAltitude * 180) / Math.PI

  // Use dark mode from sunset through nautical twilight, then night mode.
  if (altitudeDegrees >= 0) {
    return 'light'
  }
  if (altitudeDegrees >= -12) {
    return 'dark'
  }
  return 'night'
}
