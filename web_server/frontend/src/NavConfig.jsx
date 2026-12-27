import { useEffect, useState } from 'react'
import { fetchConfig, fetchGps, fetchStations, saveConfig } from './api.js'

const stationLetters = 'ABCDEFGHIJKLMNOPQRSTUVWX'
const messageLetters = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'
const fixedMessageLetters = new Set(['A', 'B', 'D', 'L'])
const requiredTags = ['stations518', 'messages518', 'stations490', 'messages490']
const earthRadiusNauticalMiles = 3440.065

function getErrorMessage(error) {
  return error instanceof Error ? error.message : 'An unexpected error occurred.'
}

function parseCoordinate(value) {
  const coordinate = Number(value.trim().replace(',', '.'))
  return Number.isFinite(coordinate) ? coordinate : null
}

function getStationLettersInRange(stations, frequency, position) {
  const stationIds = new Set()
  const latitude = (position.lat * Math.PI) / 180
  const longitude = (position.lon * Math.PI) / 180

  stations.forEach((station) => {
    if (station.freq !== frequency || station.Range <= 0) {
      return
    }

    const stationLatitude = parseCoordinate(station.Lat)
    const stationLongitude = parseCoordinate(station.Lon)
    if (stationLatitude === null || stationLongitude === null) {
      return
    }

    const latitudeDifference = ((stationLatitude * Math.PI) / 180) - latitude
    const longitudeDifference = ((stationLongitude * Math.PI) / 180) - longitude
    const haversine =
      Math.sin(latitudeDifference / 2) ** 2 +
      Math.cos(latitude) *
        Math.cos((stationLatitude * Math.PI) / 180) *
        Math.sin(longitudeDifference / 2) ** 2
    const clampedHaversine = Math.min(1, haversine)
    const centralAngle =
      2 *
      Math.atan2(
        Math.sqrt(clampedHaversine),
        Math.sqrt(1 - clampedHaversine),
      )
    const distance = earthRadiusNauticalMiles * centralAngle

    if (distance <= station.Range) {
      stationIds.add(station.ID)
    }
  })

  return new Set(
    stationLetters.split('').filter((letter) => stationIds.has(letter)),
  )
}

function LetterSelector({
  label,
  letters,
  selected,
  disabledLetters,
  disabled,
  actions,
  onToggle,
}) {
  return (
    <fieldset className="letter-selector" disabled={disabled}>
      <legend>{label}</legend>
      {actions}
      <div className="letter-grid">
        {letters.split('').map((letter) => {
          const fixed = disabledLetters?.has(letter) ?? false
          const isSelected = selected.includes(letter)

          return (
            <button
              key={letter}
              className={isSelected ? 'letter-button selected' : 'letter-button'}
              type="button"
              aria-pressed={isSelected}
              aria-label={`${label} ${letter}${fixed ? ', always enabled' : ''}`}
              disabled={fixed}
              onClick={() => onToggle(letter)}
            >
              {letter}
            </button>
          )
        })}
      </div>
    </fieldset>
  )
}

function NavConfig() {
  const [settings, setSettings] = useState(null)
  const [stations, setStations] = useState(null)
  const [gpsPosition, setGpsPosition] = useState(null)
  const [loading, setLoading] = useState(true)
  const [saving, setSaving] = useState(false)
  const [error, setError] = useState('')
  const [stationError, setStationError] = useState('')
  const [gpsError, setGpsError] = useState('')

  useEffect(() => {
    let active = true

    async function loadConfig() {
      try {
        const config = await fetchConfig()
        const nextSettings = Object.fromEntries(
          config.map(({ tag, value }) => [tag, value]),
        )
        const missingTag = requiredTags.find((tag) => !(tag in nextSettings))

        if (missingTag) {
          throw new Error(`The receiver configuration is missing "${missingTag}".`)
        }

        if (active) {
          setSettings(nextSettings)
          setError('')
        }
      } catch (requestError) {
        if (active) {
          setError(getErrorMessage(requestError))
        }
      } finally {
        if (active) {
          setLoading(false)
        }
      }
    }

    loadConfig()
    return () => {
      active = false
    }
  }, [])

  useEffect(() => {
    let active = true

    async function loadStations() {
      try {
        const stationList = await fetchStations()
        if (active) {
          setStations(stationList)
          setStationError('')
        }
      } catch (requestError) {
        if (active) {
          setStationError(getErrorMessage(requestError))
        }
      }
    }

    loadStations()
    return () => {
      active = false
    }
  }, [])

  useEffect(() => {
    let active = true

    async function updateGpsPosition() {
      try {
        const gps = await fetchGps()
        if (active) {
          const hasPosition =
            typeof gps.lat === 'number' && typeof gps.lon === 'number'
          setGpsPosition(hasPosition ? { lat: gps.lat, lon: gps.lon } : null)
          setGpsError('')
        }
      } catch (requestError) {
        if (active) {
          setGpsPosition(null)
          setGpsError(getErrorMessage(requestError))
        }
      }
    }

    updateGpsPosition()
    const intervalId = window.setInterval(updateGpsPosition, 10000)
    return () => {
      active = false
      window.clearInterval(intervalId)
    }
  }, [])

  async function updateSetting(tag, nextValue) {
    if (settings[tag] === nextValue) {
      return
    }

    setSaving(true)
    setError('')

    try {
      await saveConfig(tag, nextValue)
      setSettings((current) => ({ ...current, [tag]: nextValue }))
    } catch (requestError) {
      setError(getErrorMessage(requestError))
    } finally {
      setSaving(false)
    }
  }

  async function toggleLetter(tag, letter) {
    const currentValue = settings[tag]
    const nextValue = currentValue.includes(letter)
      ? currentValue.replace(letter, '')
      : [...currentValue, letter].sort().join('')

    await updateSetting(tag, nextValue)
  }

  async function selectStationLetters(tag, selectedLetters) {
    const nextValue = stationLetters
      .split('')
      .filter((letter) => selectedLetters.has(letter))
      .join('')
    await updateSetting(tag, nextValue)
  }

  if (loading) {
    return <p className="status-message">Loading configuration…</p>
  }

  if (!settings) {
    return <p className="error-message" role="alert">{error}</p>
  }

  return (
    <div className="configuration-view" aria-busy={saving}>
      <div className="section-heading">
        <div>
          <h2>Message filters</h2>
          <p>Choose which stations and message types to receive.</p>
        </div>
        {saving && <span className="status-message">Saving…</span>}
      </div>

      {error && <p className="error-message" role="alert">{error}</p>}
      {stationError && <p className="error-message" role="alert">{stationError}</p>}
      {gpsError && <p className="error-message" role="alert">{gpsError}</p>}
      {[518, 490].map((frequency) => {
        const stationTag = `stations${frequency}`
        const messageTag = `messages${frequency}`
        const inRangeLetters =
          stations && gpsPosition
            ? getStationLettersInRange(stations, frequency, gpsPosition)
            : null

        return (
          <section className="frequency-section" key={frequency}>
            <h3>{frequency} kHz</h3>
            <LetterSelector
              label="Stations"
              letters={stationLetters}
              selected={settings[stationTag]}
              disabled={saving}
              actions={
                <div className="selection-actions">
                  <button
                    className="selection-chip"
                    type="button"
                    disabled={saving}
                    onClick={() =>
                      selectStationLetters(stationTag, new Set(stationLetters))
                    }
                  >
                    All
                  </button>
                  <button
                    className="selection-chip"
                    type="button"
                    disabled={saving}
                    onClick={() => selectStationLetters(stationTag, new Set())}
                  >
                    None
                  </button>
                  {inRangeLetters && (
                    <button
                      className="selection-chip"
                      type="button"
                      disabled={saving}
                      onClick={() =>
                        selectStationLetters(stationTag, inRangeLetters)
                      }
                    >
                      In range
                    </button>
                  )}
                </div>
              }
              onToggle={(letter) => toggleLetter(stationTag, letter)}
            />
            <LetterSelector
              label="Message types"
              letters={messageLetters}
              selected={settings[messageTag]}
              disabledLetters={fixedMessageLetters}
              disabled={saving}
              onToggle={(letter) => toggleLetter(messageTag, letter)}
            />
          </section>
        )
      })}
      <p className="configuration-note">
        A, B, D and L message types are always enabled.
      </p>
    </div>
  )
}

export default NavConfig
