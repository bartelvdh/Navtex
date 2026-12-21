import { useCallback, useEffect, useRef, useState } from 'react'
import ExpandMoreIcon from '@mui/icons-material/ExpandMore'
import {
  Accordion,
  AccordionDetails,
  AccordionSummary,
  Alert,
  Box,
  Button,
  Chip,
  CircularProgress,
  Stack,
  Typography,
} from '@mui/material'
import { fetchMessageText, fetchMessages } from './api.js'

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

async function requestMessages() {
  try {
    return { messages: await fetchMessages(), error: '' }
  } catch (error) {
    return { messages: null, error: getErrorMessage(error) }
  }
}

function Navtex() {
  const [messages, setMessages] = useState([])
  const [expandedMessageId, setExpandedMessageId] = useState(null)
  const [messageText, setMessageText] = useState('')
  const [loading, setLoading] = useState(true)
  const [detailLoading, setDetailLoading] = useState(false)
  const [error, setError] = useState('')
  const [detailError, setDetailError] = useState('')
  const detailRequestId = useRef(0)

  const refreshMessages = useCallback(async () => {
    const result = await requestMessages()
    if (result.messages) {
      setMessages(result.messages)
    }
    setError(result.error)
    setLoading(false)
  }, [])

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
      <Stack
        direction="row"
        alignItems="center"
        justifyContent="space-between"
        spacing={2}
        sx={{ mb: 2 }}
      >
        <Box>
          <Typography variant="h5" component="h1">
            Received messages
          </Typography>
          <Typography variant="body2" color="text.secondary">
            Select a message to read its full text.
          </Typography>
        </Box>
        <Button
          variant="outlined"
          onClick={refreshMessages}
          disabled={loading}
        >
          Refresh
        </Button>
      </Stack>

      {error && <Alert severity="error" sx={{ mb: 2 }}>{error}</Alert>}
      {loading ? (
        <Stack direction="row" alignItems="center" spacing={1}>
          <CircularProgress size={20} />
          <Typography color="text.secondary">Loading messages…</Typography>
        </Stack>
      ) : messages.length === 0 ? (
        <Typography color="text.secondary" sx={{ py: 3, textAlign: 'center' }}>
          No messages match the current configuration.
        </Typography>
      ) : (
        <Stack spacing={1}>
          {messages.map((message) => {
            const expanded = expandedMessageId === message.id
            const messageContentId = `message-content-${message.id}`
            const hasQualityData =
              Number.isInteger(message.char_count) &&
              message.char_count > 0 &&
              Number.isInteger(message.error_count)
            const errorRate = hasQualityData
              ? (message.error_count / message.char_count) * 100
              : null
            const isComplete = message.is_complete === 1
            const isIncomplete = message.is_complete === 0

            return (
              <Accordion
                key={message.id}
                expanded={expanded}
                onChange={(_, isExpanded) =>
                  handleMessageExpansion(message, isExpanded)
                }
                disableGutters
                elevation={0}
                sx={{
                  border: 1,
                  borderColor: 'divider',
                  borderLeftWidth: message.age === 'NEW' ? 4 : 1,
                  borderLeftColor:
                    message.age === 'NEW' ? 'primary.main' : 'divider',
                  borderRadius: '8px !important',
                  '&:before': { display: 'none' },
                  overflow: 'hidden',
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
                  <Typography variant="body2" color="text.secondary">
                    {message.freq} kHz
                  </Typography>
                  <Typography variant="body2" color="text.secondary">
                    {message.type}
                  </Typography>
                  <Typography
                    variant="body2"
                    color="text.secondary"
                    sx={{ ml: { sm: 'auto' } }}
                  >
                    {message.timestamp}
                  </Typography>
                  <Typography variant="body2" color="text.secondary">
                    {hasQualityData
                      ? `${message.error_count}/${message.char_count} errors (${errorRate.toFixed(1)}%)`
                      : 'Error rate unavailable'}
                  </Typography>
                  <Chip
                    size="small"
                    label={
                      isComplete
                        ? 'Complete'
                        : isIncomplete
                          ? 'Incomplete'
                          : 'Status unknown'
                    }
                    color={
                      isComplete
                        ? 'success'
                        : isIncomplete
                          ? 'warning'
                          : 'default'
                    }
                    variant="outlined"
                  />
                </AccordionSummary>
                <AccordionDetails
                  id={messageContentId}
                  onClick={() => handleMessageExpansion(message, false)}
                  sx={{
                    borderTop: 1,
                    borderColor: 'divider',
                    cursor: 'pointer',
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
                        lineHeight: 1.6,
                      }}
                    >
                      {messageText}
                    </Box>
                  )}
                </AccordionDetails>
              </Accordion>
            )
          })}
        </Stack>
      )}
    </div>
  )
}

export default Navtex
