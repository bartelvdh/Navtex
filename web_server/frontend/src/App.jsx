import { useState } from 'react'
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
import './App.css'

const theme = createTheme({
  palette: {
    primary: { main: '#176b87' },
    background: { default: '#f7f9fb' },
    text: { primary: '#17283b', secondary: '#627285' },
  },
  typography: {
    fontFamily:
      'Inter, ui-sans-serif, system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif',
  },
})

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

  return (
    <ThemeProvider theme={theme}>
      <CssBaseline />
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
                color: 'rgba(255, 255, 255, 0.78)',
                fontSize: '0.95rem',
                fontWeight: 600,
                textTransform: 'none',
              },
              '& .Mui-selected': { color: '#fff !important' },
              '& .MuiTabs-indicator': { height: 3, backgroundColor: '#fff' },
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
          {activeTab === 'messages' && <Navtex />}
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
    </ThemeProvider>
  )
}

export default App
