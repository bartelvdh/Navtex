import { useEffect, useState } from 'react'
import Tooltip from '@mui/material/Tooltip'
import {
  fetchConfig,
  fetchGps,
  fetchInRangeStations,
  saveConfig,
} from './api.js'

const stationLetters = 'ABCDEFGHIJKLMNOPQRSTUVWX'
const messageLetters = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'
const messageTypeDescriptions = {
  A: 'Navigational warnings; always enabled',
  B: 'Meteorological warnings; always enabled',
  C: 'Ice reports',
  D: 'Search and rescue and piracy warnings; always enabled',
  E: 'Meteorological forecasts',
  F: 'Pilot service messages',
  G: 'AIS messages',
  H: 'LORAN messages',
  I: 'Not currently used; formerly OMEGA navigation messages',
  J: 'Satellite navigation messages, such as GPS or GLONASS',
  K: 'Other electronic navigation aid messages',
  L: 'Additional navigational warnings; always enabled',
  M: 'Reserved; no standard subject assigned',
  N: 'Reserved; no standard subject assigned',
  O: 'Reserved; no standard subject assigned',
  P: 'Reserved; no standard subject assigned',
  Q: 'Reserved; no standard subject assigned',
  R: 'Reserved; no standard subject assigned',
  S: 'Reserved; no standard subject assigned',
  T: 'Test transmissions (UK use)',
  U: 'Reserved; no standard subject assigned',
  V: 'Notice to fishermen (US use; currently unused)',
  W: 'Environmental messages (US use; currently unused)',
  X: 'Special services assigned by the IMO NAVTEX Panel',
  Y: 'Special services assigned by the IMO NAVTEX Panel',
  Z: 'No message on hand',
}
const fixedMessageLetters = new Set(['A', 'B', 'D', 'L'])
const requiredTags = ['stations518', 'messages518', 'stations490', 'messages490']

function getErrorMessage(error) {
  return error instanceof Error ? error.message : 'An unexpected error occurred.'
}

function LetterSelector({
  label,
  letters,
  selected,
  disabledLetters,
  disabled,
  actions,
  stationInfoByLetter,
  letterDescriptions,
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
          const stationInfo = stationInfoByLetter?.get(letter)
          const tooltipText = stationInfoByLetter
            ? stationInfo
              ? `${stationInfo.name} (${stationInfo.distance.toFixed(1)} NM)`
              : 'No station in range'
            : letterDescriptions?.[letter] ?? ''

          return (
            <Tooltip
              key={letter}
              title={tooltipText}
              enterDelay={250}
              enterNextDelay={250}
              placement="top"
              describeChild
            >
              <button
                className={isSelected ? 'letter-button selected' : 'letter-button'}
                type="button"
                aria-pressed={isSelected}
                aria-label={`${label} ${letter}${fixed ? ', always enabled' : ''}${tooltipText ? `, ${tooltipText}` : ''}`}
                disabled={fixed}
                onClick={() => onToggle(letter)}
              >
                {letter}
              </button>
            </Tooltip>
          )
        })}
      </div>
    </fieldset>
  )
}

function NavConfig() {
  const [settings, setSettings] = useState(null)
  const [inRangeStations, setInRangeStations] = useState(null)
  const [loading, setLoading] = useState(true)
  const [saving, setSaving] = useState(false)
  const [error, setError] = useState('')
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

    async function updateGpsPosition() {
      try {
        const gps = await fetchGps()
        if (!active) {
          return
        }

        const hasPosition =
          typeof gps.lat === 'number' && typeof gps.lon === 'number'
        if (!hasPosition) {
          setInRangeStations(null)
          setGpsError('')
          return
        }

        const ranges = await fetchInRangeStations(gps.lat, gps.lon)
        if (active) {
          setInRangeStations({
            518: new Map(
              ranges['518'].map(({ id, name, distance }) => [
                id,
                { name, distance },
              ]),
            ),
            490: new Map(
              ranges['490'].map(({ id, name, distance }) => [
                id,
                { name, distance },
              ]),
            ),
          })
          setGpsError('')
        }
      } catch (requestError) {
        if (active) {
          setInRangeStations(null)
          setGpsError(getErrorMessage(requestError))
        }
      }
    }

    updateGpsPosition()
    const intervalId = window.setInterval(updateGpsPosition, 5 * 60 * 1000)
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
          <p>Choose which stations and message types to display.</p>
        </div>
        {saving && <span className="status-message">Saving…</span>}
      </div>

      {error && <p className="error-message" role="alert">{error}</p>}
      {gpsError && <p className="error-message" role="alert">{gpsError}</p>}
      {[518, 490].map((frequency) => {
        const stationTag = `stations${frequency}`
        const messageTag = `messages${frequency}`
        const stationInfoByLetter = inRangeStations?.[frequency] ?? null
        const inRangeLetters = stationInfoByLetter
          ? new Set(stationInfoByLetter.keys())
          : null

        return (
          <section className="frequency-section" key={frequency}>
            <h3>{frequency} kHz</h3>
            <LetterSelector
              label="Stations"
              letters={stationLetters}
              selected={settings[stationTag]}
              disabled={saving}
              stationInfoByLetter={stationInfoByLetter}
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
              letterDescriptions={messageTypeDescriptions}
              onToggle={(letter) => toggleLetter(messageTag, letter)}
            />
          </section>
        )
      })}
      <p className="configuration-note">
        A, B, D and L message types are always enabled.
      </p>
      <p className="configuration-note">
        This page only configures which messages are displayed. <br />
        It does not affect which messages are received or stored by the receiver process.
      </p>
    </div>
  )
}

export default NavConfig
