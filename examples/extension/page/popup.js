import { openPanel } from './blood/extension.js'

const panel = await openPanel({
  async onMessage() {
    const [tab] = await chrome.tabs.query({ active: true, currentWindow: true })
    panel.send(new TextEncoder().encode(tab?.title || 'This tab has no title'))
  },
})
