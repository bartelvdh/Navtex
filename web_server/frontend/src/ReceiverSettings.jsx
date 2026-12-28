import { useEffect, useState } from 'react'
import {
  Checkbox,
  FormControl,
  FormControlLabel,
  InputLabel,
  MenuItem,
  Select,
} from '@mui/material'
import { fetchConfig, fetchDevices, saveConfig } from './api.js'
import NumberField from './NumberField.jsx'

const minGain = 0
const maxGain = 50

const requiredTags = [
  'Rx1brand',
  'Rx1type',
  'Rx1sn',
  'Rx1port',
  'Rx1biasT',
  'Rx1gain',
]
const portTypes = new Map([
  ['rspdx', ['A', 'B', 'C']],
  ['rspdxr2', ['A', 'B', 'C']],
  ['rsp2', ['A', 'B', 'C']],
])

function getErrorMessage(error) {
  return error instanceof Error ? error.message : 'An unexpected error occurred.'
}

function deviceKey(device) {
  return JSON.stringify([device.brand, device.type, device.serial])
}

function ReceiverSettings() {
  const [settings, setSettings] = useState(null)
  const [devices, setDevices] = useState([])
  const [gainDraft, setGainDraft] = useState(10)
  const [loading, setLoading] = useState(true)
  const [saving, setSaving] = useState(false)
  const [error, setError] = useState('')

  useEffect(() => {
    let active = true

    async function loadSettings() {
      try {
        const [config, availableDevices] = await Promise.all([
          fetchConfig(),
          fetchDevices(),
        ])
        const nextSettings = Object.fromEntries(
          config.map(({ tag, value }) => [tag, value]),
        )
        const missingTag = requiredTags.find((tag) => !(tag in nextSettings))

        if (missingTag) {
          throw new Error(`The receiver settings are missing "${missingTag}".`)
        }

        if (active) {
          setSettings(nextSettings)
          const configuredGain = Number(nextSettings.Rx1gain)
          setGainDraft(
            nextSettings.Rx1gain.trim() !== '' && Number.isFinite(configuredGain)
              ? configuredGain
              : 10,
          )
          setDevices(availableDevices)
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

    loadSettings()
    return () => {
      active = false
    }
  }, [])

  async function saveValues(values) {
    setSaving(true)
    setError('')

    try {
      for (const [tag, value] of Object.entries(values)) {
        await saveConfig(tag, value)
        setSettings((current) => ({ ...current, [tag]: value }))
      }
    } catch (requestError) {
      setError(getErrorMessage(requestError))
    } finally {
      setSaving(false)
    }
  }

  if (loading) {
    return <p className="status-message">Loading receiver settings…</p>
  }

  if (!settings) {
    return <p className="error-message" role="alert">{error}</p>
  }

  const selectedDevice = devices.find(
    (device) =>
      device.brand === settings.Rx1brand &&
      device.type === settings.Rx1type &&
      device.serial === settings.Rx1sn,
  )
  const availablePorts = selectedDevice
    ? portTypes.get(selectedDevice.type.toLowerCase()) ?? []
    : []
  const biasTAvailable =
    selectedDevice?.brand === 'rtl-sdr' ||
    (selectedDevice?.brand === 'SDRplay' &&
      availablePorts.length > 0 &&
      settings.Rx1port === 'B')
  const gainError =
    gainDraft === null ||
    !Number.isFinite(gainDraft) ||
    gainDraft < minGain ||
    gainDraft > maxGain

  function chooseDevice(key) {
    const device = devices.find((candidate) => deviceKey(candidate) === key)
    if (!device) {
      return
    }

    void saveValues({
      Rx1brand: device.brand,
      Rx1type: device.type,
      Rx1sn: device.serial,
      Rx1port:
        device.brand === 'SDRplay' &&
        portTypes.has(device.type.toLowerCase())
          ? 'A'
          : '',
      Rx1biasT: '0',
    })
  }

  return (
    <div className="configuration-view" aria-busy={saving}>
      <div className="section-heading">
        <div>
          <h2>Receiver device</h2>
          <p>Select and configure the SDR to use</p>
        </div>
        {saving && <span className="status-message">Saving…</span>}
      </div>

      {error && <p className="error-message" role="alert">{error}</p>}

      <section className="frequency-section receiver-device-section">
        <FormControl fullWidth>
          <InputLabel id="rx1-device-label">Device</InputLabel>
          <Select
            labelId="rx1-device-label"
            label="Device"
            value={selectedDevice ? deviceKey(selectedDevice) : ''}
            disabled={saving}
            onChange={(event) => chooseDevice(event.target.value)}
          >
            <MenuItem value="">
              <em>Select a detected device</em>
            </MenuItem>
            {devices.map((device, index) => (
              <MenuItem
                key={`${deviceKey(device)}-${index}`}
                value={deviceKey(device)}
              >
                {device.brand} — {device.type}
                {device.serial ? ` (${device.serial})` : ''}
              </MenuItem>
            ))}
          </Select>
        </FormControl>
        {devices.length === 0 && (
          <p className="configuration-note">
            No SDR devices have been detected by the receiver process.
          </p>
        )}

        {selectedDevice && (
          <>
            <h3>Device options</h3>
            {availablePorts.length > 0 && (
              <FormControl fullWidth sx={{ mb: 1 }}>
                <InputLabel id="rx1-port-label">Port</InputLabel>
                <Select
                  labelId="rx1-port-label"
                  label="Port"
                  value={availablePorts.includes(settings.Rx1port) ? settings.Rx1port : 'A'}
                  disabled={saving}
                  onChange={(event) => {
                    const port = event.target.value
                    void saveValues({
                      Rx1port: port,
                      ...(port === 'B' ? {} : { Rx1biasT: '0' }),
                    })
                  }}
                >
                  {availablePorts.map((port) => (
                    <MenuItem key={port} value={port}>
                      {selectedDevice.type.toLowerCase() === 'rsp2' && port === 'C'
                        ? 'Hi-Z'
                        : port}
                    </MenuItem>
                  ))}
                </Select>
              </FormControl>
            )}

            <FormControlLabel
              sx={{ display: 'flex', m: 0, mb: 1 }}
              control={
                <Checkbox
                  checked={biasTAvailable && settings.Rx1biasT === '1'}
                  disabled={saving || !biasTAvailable}
                  onChange={(event) => {
                    void saveValues({ Rx1biasT: event.target.checked ? '1' : '0' })
                  }}
                />
              }
              label="Enable bias-T"
            />

            {selectedDevice.brand === 'rtl-sdr' && (
              <div className="gain-control">
                <NumberField
                  label="Gain (dB)"
                  value={gainDraft}
                  min={minGain}
                  max={maxGain}
                  step={1}
                  allowOutOfRange
                  error={gainError}
                  helperText={
                    gainError
                      ? 'Enter value between 0 and 50'
                      : 'Range: 0–50dB; default: 10dB'
                  }
                  disabled={saving}
                  onValueChange={setGainDraft}
                  onValueCommitted={(value) => {
                    const configuredGain = Number(settings.Rx1gain)
                    const gainUnchanged =
                      settings.Rx1gain.trim() !== '' &&
                      Number.isFinite(configuredGain) &&
                      value === configuredGain
                    if (
                      value !== null &&
                      Number.isFinite(value) &&
                      value >= minGain &&
                      value <= maxGain &&
                      !gainUnchanged
                    ) {
                      void saveValues({ Rx1gain: String(value) })
                    }
                  }}
                  sx={{ width: '100%', maxWidth: 220 }}
                />
              </div>
            )}
          </>
        )}
      </section>
    </div>
  )
}

export default ReceiverSettings
