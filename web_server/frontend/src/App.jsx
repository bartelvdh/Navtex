import { useEffect, useMemo, useState } from 'react'
import {
  AppBar,
  Box,
  CssBaseline,
  Tab,
  Tabs,
  ThemeProvider,
  Toolbar,
  Typography,
  createTheme,
} from '@mui/material'
import MarkunreadOutlinedIcon from '@mui/icons-material/MarkunreadOutlined'
import SettingsOutlinedIcon from '@mui/icons-material/SettingsOutlined'
import TuneRoundedIcon from '@mui/icons-material/TuneRounded'
import NavConfig from './NavConfig.jsx'
import Navtex from './Navtex.jsx'
import ReceiverSettings from './ReceiverSettings.jsx'
import DisplaySettings from './DisplaySettings.jsx'
import { fetchGps } from './api.js'
import { getAutomaticDisplayMode } from './displayMode.js'
import './App.css'

const displayModes = ['light', 'dark', 'night', 'auto']
const displayModeStorageKey = 'navtex-display-mode'

function readDisplayMode() {
  const storedMode = window.localStorage.getItem(displayModeStorageKey)
  return displayModes.includes(storedMode) ? storedMode : 'light'
}

function getErrorMessage(error) {
  return error instanceof Error ? error.message : 'An unexpected error occurred.'
}

function ResponsiveTabLabel({ label, Icon }) {
  return (
    <>
      <Box component="span" sx={{ display: { xs: 'none', sm: 'inline' } }}>
        {label}
      </Box>
      <Box
        component="span"
        aria-hidden="true"
        sx={{
          display: { xs: 'inline-flex', sm: 'none' },
          alignItems: 'center',
        }}
      >
        <Icon fontSize="small" />
      </Box>
    </>
  )
}

function App() {
  const [activeTab, setActiveTab] = useState('messages')
  const [displayMode, setDisplayMode] = useState(readDisplayMode)
  const [gps, setGps] = useState(null)
  const [gpsError, setGpsError] = useState('')
  const [now, setNow] = useState(() => new Date())

  useEffect(() => {
    window.localStorage.setItem(displayModeStorageKey, displayMode)
  }, [displayMode])

  useEffect(() => {
    let active = true
    let timeoutId

    async function updateGps() {
      try {
        const status = await fetchGps()
        if (active) {
          setGps(status)
          setGpsError('')
        }
      } catch (requestError) {
        if (active) {
          setGpsError(getErrorMessage(requestError))
        }
      } finally {
        if (active) {
          timeoutId = window.setTimeout(updateGps, 5000)
        }
      }
    }

    updateGps()
    return () => {
      active = false
      window.clearTimeout(timeoutId)
    }
  }, [])

  useEffect(() => {
    const intervalId = window.setInterval(() => setNow(new Date()), 60000)
    return () => window.clearInterval(intervalId)
  }, [])

  const gpsAvailable =
    gps?.connected &&
    Number.isFinite(gps.lat) &&
    Number.isFinite(gps.lon)
  const effectiveMode =
    displayMode === 'auto' && gpsAvailable
      ? getAutomaticDisplayMode(gps.lat, gps.lon, now)
      : displayMode === 'auto'
        ? 'light'
        : displayMode
  const theme = useMemo(() => {
    const paletteByMode = {
      light: {
        mode: 'light',
        primary: { main: '#176b87' },
        background: { default: '#f7f9fb', paper: '#ffffff' },
        text: { primary: '#17283b', secondary: '#627285' },
      },
      dark: {
        mode: 'dark',
        primary: { main: '#72bfd2' },
        background: { default: '#101820', paper: '#19242e' },
        text: { primary: '#e0e8ed', secondary: '#a6b5c1' },
        divider: '#354451',
      },
      night: {
        mode: 'dark',
        primary: { main: '#4b1717', contrastText: '#692323' },
        secondary: { main: '#381212' },
        background: { default: '#000000', paper: '#030000' },
        text: { primary: '#692424', secondary: '#401919' },
        divider: '#260b0b',
        error: { main: '#581919' },
        warning: { main: '#4a2020' },
        info: { main: '#431818' },
        success: { main: '#3d1616' },
        action: {
          active: '#512020',
          hover: 'rgba(80, 10, 10, 0.12)',
          selected: 'rgba(90, 10, 10, 0.2)',
          disabled: 'rgba(80, 20, 20, 0.26)',
          disabledBackground: 'rgba(80, 0, 0, 0.12)',
        },
      },
    }

    return createTheme({
      palette: paletteByMode[effectiveMode],
      typography: {
        fontFamily:
          'Inter, ui-sans-serif, system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif',
      },
      ...(effectiveMode === 'night' && {
        components: {
          MuiAppBar: {
            styleOverrides: {
              root: {
                backgroundColor: '#030000',
                color: '#692424',
              },
            },
          },
        },
      }),
    })
  }, [effectiveMode])

  return (
    <ThemeProvider theme={theme}>
      <CssBaseline />
      <Box className={`app-root app-theme--${effectiveMode}`}>
        <AppBar position="static" elevation={1}>
          <Toolbar
            sx={{
              width: '100%',
              maxWidth: '80rem',
              mx: 'auto',
              px: { xs: 2, sm: 3 },
            }}
          >
            <Typography
              variant="h6"
              component="p"
              sx={{ fontWeight: 700, fontSize: { xs: '0.9rem', sm: '1.25rem' } }}
            >
              NAVTEX RECEIVER
            </Typography>
            <Tabs
              value={activeTab}
              onChange={(_, value) => setActiveTab(value)}
              aria-label="Receiver views"
              variant="scrollable"
              scrollButtons="auto"
              textColor="inherit"
              sx={{
                ml: 'auto',
                minHeight: { xs: 56, sm: 64 },
                '& .MuiTab-root': {
                  minWidth: { xs: 48, sm: 90 },
                  px: { xs: 1, sm: 2 },
                  minHeight: { xs: 56, sm: 64 },
                  color:
                    effectiveMode === 'night'
                      ? '#401919'
                      : 'rgba(255, 255, 255, 0.78)',
                  fontSize: '0.95rem',
                  fontWeight: 600,
                  textTransform: 'none',
                },
                '& .Mui-selected': {
                  color: effectiveMode === 'night' ? '#692424' : '#fff !important',
                },
                '& .MuiTabs-indicator': {
                  height: 3,
                  backgroundColor: effectiveMode === 'night' ? '#4b1717' : '#fff',
                },
              }}
            >
              <Tab
                value="messages"
                label={<ResponsiveTabLabel label="Messages" Icon={MarkunreadOutlinedIcon} />}
                aria-label="Messages"
                id="receiver-tab-messages"
                aria-controls="receiver-panel-messages"
              />
              <Tab
                value="configuration"
                label={<ResponsiveTabLabel label="Configuration" Icon={TuneRoundedIcon} />}
                aria-label="Configuration"
                id="receiver-tab-configuration"
                aria-controls="receiver-panel-configuration"
              />
              <Tab
                value="settings"
                label={<ResponsiveTabLabel label="Settings" Icon={SettingsOutlinedIcon} />}
                aria-label="Settings"
                id="receiver-tab-settings"
                aria-controls="receiver-panel-settings"
              />
            </Tabs>
          </Toolbar>
        </AppBar>
        <Box component="main" className="app-shell">
          <Box
            component="section"
            id="receiver-panel-messages"
            role="tabpanel"
            aria-labelledby="receiver-tab-messages"
            hidden={activeTab !== 'messages'}
          >
            {activeTab === 'messages' && <Navtex gps={gps} gpsError={gpsError} />}
          </Box>
          <Box
            component="section"
            id="receiver-panel-configuration"
            role="tabpanel"
            aria-labelledby="receiver-tab-configuration"
            hidden={activeTab !== 'configuration'}
          >
            {activeTab === 'configuration' && <NavConfig />}
          </Box>
          <Box
            component="section"
            id="receiver-panel-settings"
            role="tabpanel"
            aria-labelledby="receiver-tab-settings"
            hidden={activeTab !== 'settings'}
          >
            {activeTab === 'settings' && (
              <>
                <DisplaySettings
                  displayMode={displayMode}
                  onDisplayModeChange={setDisplayMode}
                  gpsAvailable={gpsAvailable}
                />
                <ReceiverSettings />
              </>
            )}
          </Box>
        </Box>
      </Box>
    </ThemeProvider>
  )
}

export default App
