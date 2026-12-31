import { openRenderer } from './renderer.js'
import { createHost } from './host.js'
import { createPresent } from './present.js'

async function load(path) {
  const response = await fetch(new URL(path, import.meta.url))
  if (!response.ok) throw Error(`${path}: ${response.status}`)
  return response
}

// Text is measured once, so its fonts come first. One the page has already is left alone, and without any the system's own will do.
function loadFonts() {
  const had = new Set([...document.fonts].map(font => font.family.replace(/["']/g, '')))
  const file = `url("${new URL('inter.woff2', import.meta.url)}")`
  return Promise.allSettled([['Inter-Regular', '400'], ['Inter-Medium', '500'], ['Inter-SemiBold', '600']].map(async ([name, weight]) => {
    if (had.has(name)) await document.fonts.load(`13px "${name}"`)
    else document.fonts.add(await new FontFace(name, file, { weight }).load())
  }))
}

// One canvas, one WebAssembly instance. The browser owns the event loop.
export async function createWindow({
  canvas = document.querySelector('canvas'), typed = document.querySelector('textarea'),
  file = 'app.wasm', imports = {}, ready, addFiles = async () => [], onError = console.error, transparent = false, artwork,
} = {}) {
  if (!canvas || !typed) throw Error('The window needs a canvas and a textarea.')
  const [module] = await Promise.all([
    load(file).then(r => r.arrayBuffer()).then(bytes => WebAssembly.compile(bytes)),
    Promise.resolve(ready).then(loadFonts),
  ])
  const input = new AbortController()
  let draw, wasm, step, frame = 0, timer = 0, stopped = false
  function stop() {
    if (stopped) return
    stopped = true
    clearTimeout(timer); cancelAnimationFrame(frame)
    input.abort()
    draw?.close()
  }
  function fail(error) {
    if (stopped) return
    stop(); onError(error)
  }
  function wake() {
    if (frame || stopped || !step) return
    if (document.hidden) timer ||= setTimeout(turn, 33)
    else frame = requestAnimationFrame(turn)
  }
  function flush(present = false) {
    if (!step || stopped || !host.pending) return
    turn()
    // The runner publishes the resulting focus on the turn after polling.
    if (present && host.wait === 0 && !stopped) turn()
  }
  function turn() {
    clearTimeout(timer); cancelAnimationFrame(frame); timer = frame = 0
    if (stopped) return
    try {
      if (!step() || stopped) { stop(); return }
      if ((host.busy || host.wait === 0) && !document.hidden) wake()
      else timer = setTimeout(turn, Math.max(host.wait, 6))
    } catch (error) { fail(error) }
  }
  draw = await openRenderer(canvas, { redraw: () => host.redraw(), lost: fail, transparent, artwork: artwork && { ...artwork, wasm: () => wasm } })
  if (stopped) throw Error('The graphics stopped during startup.')
  const host = createHost(canvas, typed, () => wasm.memory, addFiles, wake, flush, input.signal)
  const env = { ...host.imports, ...createPresent(draw, host, () => wasm.memory), ...draw.artwork?.imports, ...(typeof imports === 'function' ? imports(module) : imports) }
  // The kit also imports optional desktop operations. Never stub a missing app import.
  for (const { name } of WebAssembly.Module.imports(module)) {
    if (name.startsWith('blood_ui_')) env[name] ??= () => 0n
  }
  try {
    wasm = (await WebAssembly.instantiate(module, { env })).exports
    wasm.__wasm_call_ctors()
  } catch (error) { stop(); throw error }
  return {
    wasm, canvas, signal: input.signal, artwork: draw.artwork, held: host.held, clearImages: host.clearImages, wake, stop, fail,
    run(next) {
      step = next
      document.addEventListener('visibilitychange', wake, { signal: input.signal })
      turn()
    },
  }
}
