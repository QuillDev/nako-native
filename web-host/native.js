import { createDraw } from './draw.js'
import { createHost } from './host.js'

async function load(path) {
  const response = await fetch(new URL(path, import.meta.url))
  if (!response.ok) throw Error(`${path}: ${response.status}`)
  return response
}

// One canvas, one WebAssembly instance. The browser owns the event loop.
export async function createWindow({
  canvas = document.querySelector('canvas'), typed = document.querySelector('textarea'),
  file = 'app.wasm', imports = {}, ready, addFiles = async () => [], onError = console.error, transparent = false,
} = {}) {
  if (!canvas || !typed) throw Error('The window needs a canvas and a textarea.')
  const [module] = await Promise.all([
    load(file).then(r => r.arrayBuffer()).then(bytes => WebAssembly.compile(bytes)),
    ready,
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
  draw = await createDraw(canvas, () => load('shaders.wgsl').then(r => r.text()), why => fail(Error(`The graphics stopped (${why.reason}). Reload to start again.`)), transparent)
  if (!draw) {
    const { createCanvas } = await import('./canvas.js')
    draw = createCanvas(canvas, transparent)
  }
  if (stopped) throw Error('The graphics stopped during startup.')
  const host = createHost(canvas, typed, draw, () => wasm.memory, addFiles, wake, flush, input.signal)
  const env = { ...host.imports, ...imports }
  // The kit also imports optional desktop operations. Never stub a missing app import.
  for (const { name } of WebAssembly.Module.imports(module)) {
    if (name.startsWith('blood_ui_')) env[name] ??= () => 0n
  }
  try {
    wasm = (await WebAssembly.instantiate(module, { env })).exports
    wasm.__wasm_call_ctors()
  } catch (error) { stop(); throw error }
  return {
    wasm, held: host.held, wake, stop,
    run(next) {
      step = next
      document.addEventListener('visibilitychange', wake, { signal: input.signal })
      turn()
    },
  }
}
