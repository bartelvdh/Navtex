import { useCallback, useEffect, useState } from 'react'
import { fetchMessageText, fetchMessages } from './api.js'

function getErrorMessage(error) {
  return error instanceof Error ? error.message : 'An unexpected error occurred.'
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
  const [selectedMessage, setSelectedMessage] = useState(null)
  const [messageText, setMessageText] = useState('')
  const [loading, setLoading] = useState(true)
  const [detailLoading, setDetailLoading] = useState(false)
  const [error, setError] = useState('')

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

  async function openMessage(message) {
    setSelectedMessage(message)
    setMessageText('')
    setDetailLoading(true)
    setError('')

    try {
      setMessageText(await fetchMessageText(message.id))
    } catch (requestError) {
      setError(getErrorMessage(requestError))
    } finally {
      setDetailLoading(false)
    }
  }

  async function closeMessage() {
    setSelectedMessage(null)
    setMessageText('')
    await refreshMessages()
  }

  if (selectedMessage) {
    return (
      <div className="message-detail">
        <button className="back-button" type="button" onClick={closeMessage}>
          &larr; Back to messages
        </button>
        <div className="detail-heading">
          <div>
            <p className="eyebrow">NAVTEX MESSAGE</p>
            <h2>{selectedMessage.bbbb} · {selectedMessage.type}</h2>
          </div>
          <span className="frequency">{selectedMessage.freq} kHz</span>
        </div>
        <p className="message-meta">{selectedMessage.timestamp}</p>
        {error && <p className="error-message" role="alert">{error}</p>}
        {detailLoading ? (
          <p className="status-message">Loading message…</p>
        ) : (
          <pre className="message-content">{messageText}</pre>
        )}
      </div>
    )
  }

  return (
    <div className="messages-view">
      <div className="section-heading">
        <div>
          <h2>Received messages</h2>
          <p>Select a message to read its full text.</p>
        </div>
        <button className="secondary-button" type="button" onClick={refreshMessages}>
          Refresh
        </button>
      </div>

      {error && <p className="error-message" role="alert">{error}</p>}
      {loading ? (
        <p className="status-message">Loading messages…</p>
      ) : messages.length === 0 ? (
        <p className="empty-state">No messages match the current configuration.</p>
      ) : (
        <div className="table-scroll">
          <table className="message-table">
            <thead>
              <tr>
                <th scope="col">Code</th>
                <th scope="col">Frequency</th>
                <th scope="col">Type</th>
                <th scope="col">Received</th>
                <th scope="col">Age</th>
              </tr>
            </thead>
            <tbody>
              {messages.map((message) => (
                <tr
                  key={message.id}
                  className={message.age === 'NEW' ? 'new-message' : undefined}
                >
                  <td>
                    <button
                      className="message-link"
                      type="button"
                      onClick={() => openMessage(message)}
                    >
                      {message.bbbb}
                    </button>
                  </td>
                  <td>{message.freq} kHz</td>
                  <td>{message.type}</td>
                  <td>{message.timestamp}</td>
                  <td>{message.age}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </div>
  )
}

export default Navtex
