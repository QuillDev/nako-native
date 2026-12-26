// Both renderers consume the same stable layer and band order.
import { STRIDE, NO_CLIP } from './abi.js'
const { quad: QUAD, tri: TRI, run: RUN, stroke: STROKE, image: IMAGE, clip: CLIP } = STRIDE

// Sorts a lane by layer and band, and says where each one starts.
function lane(mem, at, n, size, keyOf) {
  const keys = [], order = []
  let sorted = true
  for (let i = 0; i < n; i++) { const k = keyOf(at + i * size); if (k < 0) { sorted = false; continue } if (keys.length && k < keys[order[order.length - 1]]) sorted = false; keys[i] = k; order.push(i) }
  if (!sorted) order.sort((a, b) => keys[a] - keys[b] || a - b)
  const bytes = new Uint8Array(order.length * size), from = new Uint8Array(mem.buffer, at, n * size), parts = new Map()
  if (sorted) bytes.set(from)
  order.forEach((i, to) => { if (!sorted) bytes.set(from.subarray(i * size, (i + 1) * size), to * size); const p = parts.get(keys[i]); if (p) p[1]++; else parts.set(keys[i], [to, 1]) })
  return { bytes, parts, mem: new DataView(bytes.buffer) }
}

export function prepare(buffer, f) {
  const mem = new DataView(buffer), u = p => mem.getUint32(p, true)
  const inFrame = ix => ix === NO_CLIP || ix < f.clips[1]
  const flagged = o => p => { const v = u(p + o); return (v & 32) && v >>> 16 >= f.clips[1] ? -1 : (v & 4 ? 256 : 0) | (v >>> 8 & 255) }
  const meta = o => p => { const v = u(p + o); return inFrame(u(p + 48)) ? (v & 4 ? 256 : 0) | (v >>> 8 & 255) : -1 }
  const quads = lane(mem, f.quads[0], f.quads[1], QUAD, flagged(36)), pictures = lane(mem, f.images[0], f.images[1], IMAGE, flagged(60))
  const tris = lane(mem, f.tris[0], f.tris[1], TRI, meta(52)), strokes = lane(mem, f.strokes[0], f.strokes[1], STROKE, meta(56))
  const runs = []
  for (let i = 0; i < f.runs[1]; i++) { const p = f.runs[0] + i * RUN, a = mem.getUint8(p + 43); runs.push([(a & 128 ? 256 : 0) | ((a & 0x48) === 0x48 ? u(p + 20) & 255 : 0), p]) }
  runs.sort((a, b) => a[0] - b[0])
  const clips = Array.from(new Float32Array(buffer.slice(f.clips[0], f.clips[0] + f.clips[1] * CLIP)))
  const keys = new Set(runs.map(([key]) => key))
  for (const lane of [quads, tris, pictures, strokes]) for (const key of lane.parts.keys()) keys.add(key)
  return { mem, clips, quads, tris, pictures, strokes, runs, keys: [...keys].sort((a, b) => a - b) }
}
