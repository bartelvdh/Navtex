import { useEffect, useRef, useState } from 'react'
import ExpandMoreIcon from '@mui/icons-material/ExpandMore'
import {
  Accordion,
  AccordionDetails,
  AccordionSummary,
  Alert,
  Box,
  Chip,
  CircularProgress,
  Paper,
  Stack,
  Typography,
} from '@mui/material'
import { fetchMessageText, fetchMessages } from './api.js'

const utcClockFormatter = new Intl.DateTimeFormat('en-GB', {
  timeZone: 'UTC',
  hour: '2-digit',
  minute: '2-digit',
  second: '2-digit',
  hourCycle: 'h23',
})
const navtexStationLetters = 'ABCDEFGHIJKLMNOPQRSTUVWX'

function getNavtexSlot(date) {
  const slotIndex = Math.floor(
    ((date.getUTCHours() % 4) * 60 + date.getUTCMinutes()) / 10,
  )
  return navtexStationLetters[slotIndex]
}

function getErrorMessage(error) {
  return error instanceof Error ? error.message : 'An unexpected error occurred.'
}

function getMessageCodeClass(messageCode) {
  const classesByType = {
    A: 'message-code--navigation',
    B: 'message-code--met-warning',
    C: 'message-code--ice',
    D: 'message-code--search-rescue',
    E: 'message-code--met-forecast',
    F: 'message-code--pilot',
    L: 'message-code--navigation',
  }

  return classesByType[messageCode?.[1]] ?? 'message-code--other'
}

function getRelativeReceivedTime(timestamp) {
  if (typeof timestamp !== 'string') {
    return null
  }

  const receivedAt = Date.parse(`${timestamp.replace(' ', 'T')}Z`)
  if (!Number.isFinite(receivedAt)) {
    return null
  }

  const minutesAgo = Math.floor(Math.max(0, Date.now() - receivedAt) / 60000)
  if (minutesAgo === 0) {
    return 'just now'
  }

  const days = Math.floor(minutesAgo / 1440)
  const hours = Math.floor((minutesAgo % 1440) / 60)
  const remainingMinutes = minutesAgo % 60

  if (days > 0) {
    return `${days} day${days === 1 ? '' : 's'}${hours > 0 ? ` ${hours}h` : ''} ago`
  }
  if (hours > 0) {
    return `${hours}h${remainingMinutes > 0 ? ` ${remainingMinutes} min` : ''} ago`
  }
  return `${minutesAgo} min ago`
}

function formatCoordinate(value, degreeWidth, positiveHemisphere, negativeHemisphere) {
  const absoluteValue = Math.abs(value)
  let degrees = Math.floor(absoluteValue)
  let minutes = Number(((absoluteValue - degrees) * 60).toFixed(1))

  if (minutes === 60) {
    degrees += 1
    minutes = 0
  }

  const hemisphere = value < 0 ? negativeHemisphere : positiveHemisphere
  return `${String(degrees).padStart(degreeWidth, '0')}°${minutes
    .toFixed(1)
    .padStart(4, '0')}${hemisphere}`
}

function formatCoordinates(latitude, longitude) {
  return `${formatCoordinate(latitude, 2, 'N', 'S')} ${formatCoordinate(longitude, 3, 'E', 'W')}`
}

async function requestMessages() {
  try {
    return { messages: await fetchMessages(), error: '' }
  } catch (error) {
    return { messages: null, error: getErrorMessage(error) }
  }
}

function Navtex({ gps, gpsError, displayMode }) {
  const [messages, setMessages] = useState([])
  const [now, setNow] = useState(() => new Date())
  const [frequencyFilter, setFrequencyFilter] = useState('all')
  const [meteoOnly, setMeteoOnly] = useState(false)
  const [expandedMessageId, setExpandedMessageId] = useState(null)
  const [messageText, setMessageText] = useState('')
  const [loading, setLoading] = useState(true)
  const [detailLoading, setDetailLoading] = useState(false)
  const [error, setError] = useState('')
  const [detailError, setDetailError] = useState('')
  const detailRequestId = useRef(0)
  const meteoTimer = useRef(null)
  const previousMeteoOnly = useRef(false)

  useEffect(() => {
    let active = true

    async function loadMessages() {
      const result = await requestMessages()
      if (!active) {
        return
      }
      if (result.messages) {
        setMessages(result.messages)
      }
      setError(result.error)
      setLoading(false)
    }

    loadMessages()
    const intervalId = window.setInterval(loadMessages, 121000)

    return () => {
      active = false
      window.clearInterval(intervalId)
    }
  }, [])

  useEffect(
    () => () => window.clearTimeout(meteoTimer.current),
    [],
  )

  useEffect(() => {
    const intervalId = window.setInterval(() => setNow(new Date()), 1000)
    return () => window.clearInterval(intervalId)
  }, [])

  useEffect(() => {
    if (
      previousMeteoOnly.current &&
      !meteoOnly &&
      expandedMessageId !== null
    ) {
      document
        .getElementById(`message-${expandedMessageId}`)
        ?.scrollIntoView({ behavior: 'smooth', block: 'nearest' })
    }

    previousMeteoOnly.current = meteoOnly
  }, [expandedMessageId, meteoOnly])

  function showMeteoMessages() {
    window.clearTimeout(meteoTimer.current)
    setMeteoOnly(true)
    meteoTimer.current = window.setTimeout(() => {
      setMeteoOnly(false)
      meteoTimer.current = null
    }, 5000)
  }

  const visibleMessages = messages.filter((message) => {
    const matchesFrequency =
      frequencyFilter === 'all' ||
      Number(message.freq) === Number(frequencyFilter)
    const matchesMeteo =
      !meteoOnly || ['B', 'E'].includes(message.bbbb?.[1])

    return matchesFrequency && matchesMeteo
  })
  const unreadCount = visibleMessages.filter(
    (message) => message.age === 'NEW',
  ).length
  const hasGpsPosition =
    gps?.connected &&
    Number.isFinite(gps.lat) &&
    Number.isFinite(gps.lon)
  const gpsLocation = hasGpsPosition
    ? formatCoordinates(gps.lat, gps.lon)
    : gpsError
      ? 'GPS update failed'
      : !gps
        ? 'Loading GPS status…'
        : !gps.enabled
          ? 'GPS reader disabled'
          : !gps.connected
            ? 'GPSD disconnected'
            : 'Waiting for a GPS fix'
  const utcTime = utcClockFormatter.format(now)
  const navtexSlot = getNavtexSlot(now)

  async function handleMessageExpansion(message, expanded) {
    const requestId = ++detailRequestId.current
    setExpandedMessageId(expanded ? message.id : null)

    if (!expanded) {
      setDetailLoading(false)
      return
    }

    setMessageText('')
    setDetailError('')
    setDetailLoading(true)

    try {
      const text = await fetchMessageText(message.id)
      setMessages((currentMessages) =>
        currentMessages.map((currentMessage) =>
          currentMessage.id === message.id
            ? { ...currentMessage, age: '' }
            : currentMessage,
        ),
      )
      if (detailRequestId.current === requestId) {
        setMessageText(text)
      }
    } catch (requestError) {
      if (detailRequestId.current === requestId) {
        setDetailError(getErrorMessage(requestError))
      }
    } finally {
      if (detailRequestId.current === requestId) {
        setDetailLoading(false)
      }
    }
  }

  return (
    <div className="messages-view">
      <Box
        sx={{
          display: 'flex',
          justifyContent: 'space-between',
          alignItems: 'center',
          flexWrap: 'wrap',
          gap: 2,
          mb: 2,
        }}
      >
        <Stack
          spacing={1.25}
          sx={{ minWidth: 0, flex: '1 1 auto' }}
        >
          <Typography variant="body2" color="text.secondary">
            {visibleMessages.length}{' '}
            {visibleMessages.length === 1 ? 'message' : 'messages'},{' '}
            {unreadCount > 0 ? `${unreadCount} unread` : 'all read'}
          </Typography>
          <Stack direction="row" flexWrap="wrap" sx={{ gap: 1 }}>
            {[
              ['all', 'All'],
              ['518', '518 kHz'],
              ['490', '490 kHz'],
            ].map(([value, label]) => (
              <Chip
                key={value}
                label={label}
                clickable
                color={frequencyFilter === value ? 'primary' : 'default'}
                variant={frequencyFilter === value ? 'filled' : 'outlined'}
                aria-pressed={frequencyFilter === value}
                onClick={() => setFrequencyFilter(value)}
              />
            ))}
            <Chip
              label="Meteo messages"
              clickable
              color={meteoOnly ? 'primary' : 'default'}
              variant={meteoOnly ? 'filled' : 'outlined'}
              aria-pressed={meteoOnly}
              onClick={showMeteoMessages}
            />
          </Stack>
        </Stack>
        <Paper
          variant="outlined"
          aria-label="GPS coordinates and UTC time"
          sx={{ px: 1.5, py: 0.75, ml: 'auto', minWidth: { sm: 220 } }}
        >
          <Typography
            variant="body2"
            sx={{ fontWeight: 600, fontVariantNumeric: 'tabular-nums' }}
          >
            {gpsLocation}
          </Typography>
          <Typography
            variant="body2"
            sx={{ fontWeight: 600, fontVariantNumeric: 'tabular-nums' }}
          >
            {utcTime} UTC (slot {navtexSlot})
          </Typography>
          {gpsError && (
            <Typography variant="caption" color="error" component="div">
              {gpsError}
            </Typography>
          )}
        </Paper>
      </Box>

      {error && <Alert severity="error" sx={{ mb: 2 }}>{error}</Alert>}
      {loading ? (
        <Stack direction="row" alignItems="center" spacing={1}>
          <CircularProgress size={20} />
          <Typography color="text.secondary">Loading messages…</Typography>
        </Stack>
      ) : visibleMessages.length === 0 ? (
        <Typography color="text.secondary" sx={{ py: 3, textAlign: 'center' }}>
          No messages match the current configuration.
        </Typography>
      ) : (
        <Stack spacing={1}>
          {visibleMessages.map((message) => {
            const expanded = expandedMessageId === message.id
            const messageContentId = `message-content-${message.id}`
            const relativeReceivedTime = getRelativeReceivedTime(message.timestamp)
            const hasQualityData =
              Number.isInteger(message.char_count) &&
              message.char_count > 0 &&
              Number.isInteger(message.error_count)
            const errorRate = hasQualityData
              ? (message.error_count / message.char_count) * 100
              : null
            const isComplete = message.is_complete === 1
            const isIncomplete = message.is_complete === 0
            const receiptStatus = isComplete
              ? 'fully received'
              : isIncomplete
                ? 'partially received'
                : 'receipt status unavailable'

            return (
              <Box
                key={message.id}
                id={`message-${message.id}`}
                sx={{
                  border: 1,
                  borderColor: 'divider',
                  borderLeftWidth: message.age === 'NEW' ? 4 : 1,
                  borderLeftColor:
                    message.age === 'NEW' ? 'primary.main' : 'divider',
                  borderRadius: '8px',
                  overflow: 'hidden',
                  bgcolor: 'background.paper',
                }}
              >
                <Accordion
                  expanded={expanded}
                  onChange={(_, isExpanded) =>
                    handleMessageExpansion(message, isExpanded)
                  }
                  disableGutters
                  elevation={0}
                  sx={{
                    m: 0,
                    bgcolor: 'transparent',
                    '&:before': { display: 'none' },
                    '&.Mui-expanded': { m: 0 },
                  }}
                >
                  <AccordionSummary
                    expandIcon={<ExpandMoreIcon />}
                    aria-controls={messageContentId}
                    id={`message-header-${message.id}`}
                    sx={{
                      '& .MuiAccordionSummary-content': {
                        alignItems: 'center',
                        flexWrap: 'wrap',
                        gap: { xs: 1, sm: 2 },
                      },
                    }}
                  >
                    <Box
                      component="span"
                      className={`message-code ${getMessageCodeClass(message.bbbb)}`}
                      sx={{ fontWeight: message.age === 'NEW' ? 700 : 600 }}
                    >
                      {message.bbbb}
                    </Box>
                    <Typography
                      variant="body2"
                      color="text.secondary"
                      sx={{ fontSize: '0.95rem', fontWeight: 600 }}
                    >
                      {message.freq} kHz
                    </Typography>
                    <Typography
                      variant="body2"
                      color="text.secondary"
                      sx={{ fontSize: '0.95rem', fontWeight: 600 }}
                    >
                      {message.type}
                    </Typography>
                    <Box
                      sx={{
                        ml: { sm: 'auto' },
                        display: 'flex',
                        flexDirection: 'column',
                        alignItems: { xs: 'flex-start', sm: 'flex-end' },
                        gap: 0.25,
                      }}
                    >
                      <Typography
                        variant="body2"
                        color="text.secondary"
                        sx={{ lineHeight: 1.2 }}
                      >
                        {message.timestamp}
                        {relativeReceivedTime && ` (${relativeReceivedTime})`}
                      </Typography>
                      <Stack
                        direction="row"
                        flexWrap="wrap"
                        sx={{
                          columnGap: 1.5,
                          rowGap: 0,
                          lineHeight: 1.1,
                          justifyContent: { sm: 'flex-end' },
                        }}
                      >
                        <Typography
                          variant="caption"
                          sx={{
                            color: isComplete
                              ? 'success.dark'
                              : isIncomplete
                                ? displayMode === 'night'
                                  ? 'text.secondary'
                                  : displayMode === 'dark'
                                    ? '#b6c477'
                                    : 'warning.dark'
                                : 'text.secondary',
                            fontWeight: 600,
                            lineHeight: 1.1,
                          }}
                        >
                          {receiptStatus}
                        </Typography>
                        <Typography
                          variant="caption"
                          color="text.secondary"
                          sx={{ lineHeight: 1.1 }}
                        >
                          {hasQualityData
                            ? message.error_count === 0
                              ? 'no errors'
                              : `error rate ${errorRate.toFixed(1)}%`
                            : 'error rate unavailable'}
                        </Typography>
                      </Stack>
                    </Box>
                  </AccordionSummary>
                  <AccordionDetails
                    id={messageContentId}
                    onClick={() => handleMessageExpansion(message, false)}
                    sx={{
                      borderTop: 1,
                      borderColor: 'divider',
                      cursor: 'pointer',
                      pb: 1,
                    }}
                  >
                    {detailError ? (
                      <Alert severity="error">{detailError}</Alert>
                    ) : detailLoading ? (
                      <Stack direction="row" alignItems="center" spacing={1}>
                        <CircularProgress size={20} />
                        <Typography color="text.secondary">
                          Loading message…
                        </Typography>
                      </Stack>
                    ) : (
                      <Box
                        component="pre"
                        sx={{
                          m: 0,
                          overflowX: 'auto',
                          overflowWrap: 'anywhere',
                          whiteSpace: 'pre-wrap',
                          fontFamily:
                            'ui-monospace, SFMono-Regular, Menlo, monospace',
                          fontSize: '0.9rem',
                          lineHeight: 1.4,
                        }}
                      >
                        {messageText}
                      </Box>
                    )}
                  </AccordionDetails>
                </Accordion>
              </Box>
            )
          })}
        </Stack>
      )}
    </div>
  )
}

export default Navtex
