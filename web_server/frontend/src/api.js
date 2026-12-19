async function getJson(path) {
  const response = await fetch(path, { cache: 'no-store' })

  if (!response.ok) {
    throw new Error(`Request failed (${response.status} ${response.statusText})`)
  }

  return response.json()
}

export async function fetchMessages() {
  const messages = await getJson('/messagelist')

  if (!Array.isArray(messages)) {
    throw new Error('The message list response was not a JSON array.')
  }

  return messages
}

export async function fetchMessageText(id) {
  const result = await getJson(`/messagetext/${encodeURIComponent(id)}`)

  if (typeof result.message !== 'string') {
    throw new Error('The message response did not contain message text.')
  }

  return result.message
}

export async function fetchConfig() {
  const config = await getJson('/config')

  if (
    !Array.isArray(config) ||
    config.some(
      (item) =>
        typeof item.tag !== 'string' || typeof item.value !== 'string',
    )
  ) {
    throw new Error('The configuration response has an unexpected format.')
  }

  return config
}

export async function saveConfig(tag, value) {
  const path = `/saveconfig/${encodeURIComponent(tag)}/${encodeURIComponent(value)}`
  const response = await fetch(path, { cache: 'no-store' })

  if (!response.ok) {
    throw new Error(`Saving configuration failed (${response.status} ${response.statusText})`)
  }
}
