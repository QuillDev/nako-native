// An app in a browser extension's popup, side panel or tab. The extension page keeps the browser's own APIs and
// trades messages with the app, as android-view does with an activity.
import { createWindow } from './native.js'

function add(tag, style, set = {}) {
  const el = Object.assign(document.createElement(tag), set)
  el.style.cssText = style
  document.body.append(el)
  return el
}

export async function openPanel({ onMessage = () => {}, onError = console.error, imports = {}, ...options } = {}) {
  const canvas = add('canvas', 'position:fixed;inset:0;width:100%;height:100%;touch-action:none')
  const typed = add('textarea', 'position:fixed;left:0;bottom:0;width:1px;height:1px;padding:0;border:0;opacity:0;pointer-events:none',
    { tabIndex: -1, inputMode: 'none', ariaLabel: 'Keyboard input', autocomplete: 'off', autocapitalize: 'off', spellcheck: false })
  const dark = matchMedia('(prefers-color-scheme: dark)'), reduced = matchMedia('(prefers-reduced-motion: reduce)')
  const page = await createWindow({
    ...options, canvas, typed, onError(error) { canvas.hidden = true; onError(error) },
    imports: {
      ...imports,
      native_post(at, length) {
        const bytes = new Uint8Array(page.wasm.memory.buffer, at >>> 0, length).slice()
        // The app is in the middle of a turn, so answer after it.
        queueMicrotask(() => { if (!page.signal.aborted) onMessage(bytes) })
      },
    },
  })
  const { wasm, signal } = page
  let id
  function send(bytes) {
    if (signal.aborted) return
    try {
      const size = Math.max(bytes.length, 1), at = wasm.blood_alloc(size, 16) >>> 0
      new Uint8Array(wasm.memory.buffer, at, bytes.length).set(bytes)
      try { wasm.native_message(id, at, bytes.length) }
      // Messages can hold secrets.
      finally { new Uint8Array(wasm.memory.buffer, at, bytes.length).fill(0) }
      wasm.blood_free(at, size)
      page.wake()
    } catch (error) { page.fail(error) }
  }
  try {
    id = wasm.native_open(innerWidth, innerHeight, Number(reduced.matches))
    if (!id) throw Error('The window could not open.')
  } catch (error) { page.fail(error); throw error }
  dark.addEventListener('change', page.wake, { signal })
  page.run(() => wasm.native_turn(id, innerWidth, innerHeight, Number(dark.matches)))
  return { send, close: page.stop, signal }
}
