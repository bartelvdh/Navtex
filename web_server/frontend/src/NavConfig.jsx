import { useEffect, useState } from 'react'
import { fetchConfig, saveConfig } from './api.js'

const stationLetters = 'ABCDEFGHIJKLMNOPQRSTUVWX'
const messageLetters = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'
const fixedMessageLetters = new Set(['A', 'B', 'D', 'L'])
const requiredTags = ['stations518', 'messages518', 'stations490', 'messages490']

function getErrorMessage(error) {
  return error instanceof Error ? error.message : 'An unexpected error occurred.'
}

function LetterSelector({ label, letters, selected, disabledLetters, disabled, onToggle }) {
  return (
    <fieldset className="letter-selector" disabled={disabled}>
      <legend>{label}</legend>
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
  const [loading, setLoading] = useState(true)
  const [saving, setSaving] = useState(false)
  const [error, setError] = useState('')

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

  async function toggleLetter(tag, letter) {
    const currentValue = settings[tag]
    const nextValue = currentValue.includes(letter)
      ? currentValue.replace(letter, '')
      : [...currentValue, letter].sort().join('')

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
      {[518, 490].map((frequency) => {
        const stationTag = `stations${frequency}`
        const messageTag = `messages${frequency}`

        return (
          <section className="frequency-section" key={frequency}>
            <h3>{frequency} kHz</h3>
            <LetterSelector
              label="Stations"
              letters={stationLetters}
              selected={settings[stationTag]}
              disabled={saving}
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
