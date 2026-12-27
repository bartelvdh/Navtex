import { useEffect, useMemo, useState } from 'react'
import {
  AppBar,
  Box,
  CssBaseline,
  IconButton,
  Menu,
  MenuItem,
  Tab,
  Tabs,
  ThemeProvider,
  Toolbar,
  Typography,
  createTheme,
} from '@mui/material'
import BrightnessMediumOutlinedIcon from '@mui/icons-material/BrightnessMediumOutlined'
import MarkunreadOutlinedIcon from '@mui/icons-material/MarkunreadOutlined'
import SettingsOutlinedIcon from '@mui/icons-material/SettingsOutlined'
import TuneRoundedIcon from '@mui/icons-material/TuneRounded'
import NavConfig from './NavConfig.jsx'
import Navtex from './Navtex.jsx'
import ReceiverSettings from './ReceiverSettings.jsx'
import { fetchGps } from './api.js'
import { getAutomaticDisplayMode } from './displayMode.js'
import './App.css'

const displayModes = ['light', 'dark', 'night', 'auto']
const displayModeStorageKey = 'navtex-display-mode'
const browserThemeColors = {
  light: '#176b87',
  dark: '#72bfd2',
  night: '#030000',
}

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
      <Box
        component="span"
        sx={{
          display: 'none',
          '@media (min-width: 720px)': { display: 'inline' },
        }}
      >
        {label}
      </Box>
      <Box
        component="span"
        aria-hidden="true"
        sx={{
          display: 'inline-flex',
          alignItems: 'center',
          '@media (min-width: 720px)': { display: 'none' },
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
  const [displayMenuAnchor, setDisplayMenuAnchor] = useState(null)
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

  useEffect(() => {
    document
      .querySelector('meta[name="theme-color"]')
      .setAttribute('content', browserThemeColors[effectiveMode])
    document.documentElement.style.colorScheme =
      effectiveMode === 'light' ? 'light' : 'dark'
  }, [effectiveMode])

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
        primary: { main: '#702b2b', contrastText: '#914040' },
        secondary: { main: '#572222' },
        background: { default: '#000000', paper: '#030000' },
        text: { primary: '#914040', secondary: '#793333' },
        divider: '#4d2020',
        error: { main: '#873737' },
        warning: { main: '#743131' },
        info: { main: '#6c2b2b' },
        success: { main: '#632727' },
        action: {
          active: '#823838',
          hover: 'rgba(130, 45, 45, 0.18)',
          selected: 'rgba(130, 45, 45, 0.24)',
          disabled: 'rgba(115, 45, 45, 0.36)',
          disabledBackground: 'rgba(90, 25, 25, 0.18)',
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
                color: '#914040',
              },
            },
          },
          MuiChip: {
            styleOverrides: {
              outlined: {
                borderColor: '#632929',
                color: '#914040',
              },
            },
          },
          MuiOutlinedInput: {
            styleOverrides: {
              root: {
                '& .MuiOutlinedInput-notchedOutline': {
                  borderColor: '#4d2020',
                },
                '&:hover .MuiOutlinedInput-notchedOutline': {
                  borderColor: '#793333',
                },
                '&.Mui-focused .MuiOutlinedInput-notchedOutline': {
                  borderColor: '#914040',
                },
              },
            },
          },
          MuiTooltip: {
            styleOverrides: {
              tooltip: {
                backgroundColor: '#0c0101',
                color: '#914040',
                border: '1px solid #632929',
              },
              arrow: {
                color: '#0c0101',
              },
            },
          },
        },
      }),
    })
  }, [effectiveMode])

  const selectedDisplayMode =
    displayMode === 'auto' && !gpsAvailable ? 'light' : displayMode

  function chooseDisplayMode(mode) {
    setDisplayMode(mode)
    setDisplayMenuAnchor(null)
  }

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
                  minWidth: 40,
                  px: 0.5,
                  minHeight: { xs: 56, sm: 64 },
                  color:
                    effectiveMode === 'night'
                      ? '#733030'
                      : 'rgba(255, 255, 255, 0.78)',
                  fontSize: '0.95rem',
                  fontWeight: 600,
                  textTransform: 'none',
                  '@media (min-width: 720px)': {
                    minWidth: 90,
                    px: 2,
                  },
                },
                '& .Mui-selected': {
                  color: effectiveMode === 'night' ? '#914040' : '#fff !important',
                },
                '& .MuiTabs-indicator': {
                  height: 3,
                  backgroundColor: effectiveMode === 'night' ? '#702b2b' : '#fff',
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
            <IconButton
              id="display-mode-button"
              aria-label="Select display mode"
              aria-haspopup="menu"
              aria-expanded={Boolean(displayMenuAnchor) || undefined}
              title="Display mode"
              color="inherit"
              onClick={(event) => setDisplayMenuAnchor(event.currentTarget)}
              sx={{ ml: { xs: 0.25, sm: 1 }, p: { xs: 0.75, sm: 1 } }}
            >
              <BrightnessMediumOutlinedIcon />
            </IconButton>
            <Menu
              anchorEl={displayMenuAnchor}
              open={Boolean(displayMenuAnchor)}
              onClose={() => setDisplayMenuAnchor(null)}
            >
              <MenuItem
                selected={selectedDisplayMode === 'light'}
                onClick={() => chooseDisplayMode('light')}
              >
                Light
              </MenuItem>
              <MenuItem
                selected={selectedDisplayMode === 'dark'}
                onClick={() => chooseDisplayMode('dark')}
              >
                Dark
              </MenuItem>
              <MenuItem
                selected={selectedDisplayMode === 'night'}
                onClick={() => chooseDisplayMode('night')}
              >
                Night (dim red)
              </MenuItem>
              {gpsAvailable && (
                <MenuItem
                  selected={selectedDisplayMode === 'auto'}
                  onClick={() => chooseDisplayMode('auto')}
                >
                  Auto (GPS twilight)
                </MenuItem>
              )}
            </Menu>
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
            {activeTab === 'messages' && (
              <Navtex
                gps={gps}
                gpsError={gpsError}
                displayMode={effectiveMode}
              />
            )}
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
            {activeTab === 'settings' && <ReceiverSettings />}
          </Box>
        </Box>
      </Box>
    </ThemeProvider>
  )
}

export default App
