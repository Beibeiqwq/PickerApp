import { ref } from 'vue'
import { fetchMessagePage, markAllMessagesRead, markMessageRead } from '../services/businessApi'

export function useMessageList(getQuery) {
  const messages = ref([])
  const loading = ref(false)
  const loadingMore = ref(false)
  const failed = ref(false)
  const nextCursor = ref('')
  const markingAllRead = ref(false)
  let requestVersion = 0

  async function loadMessages(append = false) {
    if (append && (loading.value || !nextCursor.value)) return
    const version = ++requestVersion
    loading.value = true
    loadingMore.value = append
    failed.value = false
    try {
      const page = await fetchMessagePage({ ...getQuery(), before: append ? nextCursor.value : '' })
      if (version !== requestVersion) return
      messages.value = append ? messages.value.concat(page.items) : page.items
      nextCursor.value = page.nextCursor
    } catch {
      if (version === requestVersion) failed.value = true
    } finally {
      if (version === requestVersion) {
        loading.value = false
        loadingMore.value = false
      }
    }
  }

  function reloadFilteredMessages() {
    messages.value = []
    nextCursor.value = ''
    return loadMessages()
  }

  async function ensureRead(item) {
    if (item.read) return true
    try {
      await markMessageRead(item.id)
      item.read = true
      const currentItem = messages.value.find((message) => message.id === item.id)
      if (currentItem) currentItem.read = true
      return true
    } catch {
      return false
    }
  }

  async function markAllRead() {
    markingAllRead.value = true
    const version = requestVersion
    try {
      const { updatedCount } = await markAllMessagesRead()
      if (version === requestVersion) {
        for (const item of messages.value) item.read = true
      } else {
        await loadMessages()
      }
      return updatedCount
    } finally {
      markingAllRead.value = false
    }
  }

  return { messages, loading, loadingMore, failed, nextCursor, markingAllRead, loadMessages, reloadFilteredMessages, ensureRead, markAllRead }
}
