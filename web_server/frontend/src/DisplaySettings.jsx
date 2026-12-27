import {
  FormControl,
  InputLabel,
  MenuItem,
  Select,
} from '@mui/material'

function DisplaySettings({
  displayMode,
  onDisplayModeChange,
  gpsAvailable,
}) {
  return (
    <>
      <div className="section-heading">
        <div>
          <h2>Display</h2>
          <p>Choose the screen colors for this browser.</p>
        </div>
      </div>

      <section className="frequency-section">
        <FormControl fullWidth>
          <InputLabel id="display-mode-label">Screen mode</InputLabel>
          <Select
            labelId="display-mode-label"
            label="Screen mode"
            value={displayMode === 'auto' && !gpsAvailable ? 'light' : displayMode}
            onChange={(event) => onDisplayModeChange(event.target.value)}
          >
            <MenuItem value="light">Light</MenuItem>
            <MenuItem value="dark">Dark</MenuItem>
            <MenuItem value="night">Night (dim red)</MenuItem>
            {gpsAvailable && (
              <MenuItem value="auto">Auto (GPS twilight)</MenuItem>
            )}
          </Select>
        </FormControl>
        <p className="configuration-note">
          {gpsAvailable
            ? 'Auto uses civil and nautical twilight at the current GPS position.'
            : 'Auto mode is available when GPS coordinates are available.'}
        </p>
      </section>
    </>
  )
}

export default DisplaySettings
