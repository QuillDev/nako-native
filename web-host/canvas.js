// Canvas uses the kit's rectangle painter and the same text layout as WebGPU.
import { STRIDE, NO_CLIP, QUAD_CLIP_INDEX } from './abi.js'
import { clip, color, createQuadPainter, decodeHalf } from './kit-render.js'
import { prepare } from './frame.js'
import { createText } from './text.js'

const half = (v, p) => decodeHalf(v.getUint16(p, true))
const floats = (v, p, n) => new Float32Array(v.buffer, v.byteOffset + p, n)
function stroke(ctx, v, p) {
  const [x, y, a, b, ex, ey, radius] = floats(v, p, 7)
  const from = half(v, p + 32), to = half(v, p + 34), period = half(v, p + 38)
  if (!(radius > 0 && to > from)) return
  const flags = v.getUint32(p + 56, true)
  ctx.lineWidth = radius * 2
  ctx.lineCap = flags & 1 ? 'round' : 'butt'
  if (flags & 16 && period > 0) {
    const on = period * v.getUint32(p + 52, true) / 255
    ctx.setLineDash([on, period - on])
  }
  ctx.strokeStyle = color(v, p + 40)
  ctx.beginPath()
  if (v.getUint32(p + 60, true) === 2) {
    ctx.arc(x, y, ex, a + (b - a) * from, a + (b - a) * to, b < a)
  } else {
    // Split the quadratic at the ends of the visible interval.
    const at = (x, a, end, t, u) => (1 - u) * ((1 - t) * x + t * a) + u * ((1 - t) * a + t * end)
    ctx.moveTo(at(x, a, ex, from, from), at(y, b, ey, from, from))
    ctx.quadraticCurveTo(at(x, a, ex, from, to), at(y, b, ey, from, to), at(x, a, ex, to, to), at(y, b, ey, to, to))
  }
  ctx.stroke()
}

function triangle(ctx, v, p) {
  const [x, y, a, b, ex, ey] = floats(v, p, 6)
  ctx.beginPath(); ctx.moveTo(x, y); ctx.lineTo(a, b); ctx.lineTo(ex, ey); ctx.closePath()
  ctx.fillStyle = color(v, p + 24); ctx.fill()
}

export function createCanvas(canvas, transparent = false) {
  const ctx = canvas.getContext('2d', { alpha: transparent })
  if (!ctx) throw Error('This window needs a 2D canvas or WebGPU.')
  const text = createText(ctx), images = new Map()
  let nextImage = 1
  function image(ctx, v, p) {
    const source = images.get(v.getUint32(p + 56, true))
    if (!source) return
    const [u, t, right, bottom] = floats(v, p + 32, 4)
    ctx.globalAlpha = half(v, p + 54)
    ctx.drawImage(source, u * source.width, t * source.height, (right - u) * source.width, (bottom - t) * source.height, ...floats(v, p, 4))
  }
  return {
    text,
    close() { images.clear() },
    image(id, bytes, w, h) {
      if (!w || !h || w * h * 4 > bytes.length) return 0
      const source = Object.assign(document.createElement('canvas'), { width: w, height: h })
      const pixels = new ImageData(new Uint8ClampedArray(bytes.buffer, bytes.byteOffset, w * h * 4), w, h)
      source.getContext('2d').putImageData(pixels, 0, 0)
      id ||= nextImage++
      images.set(id, source)
      return id
    },
    release(id) { images.delete(id) },
    frame(buffer, f, w, h, scale, done) {
      const { mem, clips, quads, tris, pictures, strokes, runs, keys } = prepare(buffer, f)
      text.scale(scale)
      ctx.setTransform(scale, 0, 0, scale, 0, 0)
      if (transparent) ctx.clearRect(0, 0, w, h)
      else { ctx.fillStyle = '#161618'; ctx.fillRect(0, 0, w, h) }
      const slots = new Uint8Array(buffer, f.clips[0], f.clips[1] * STRIDE.clip)
      const quad = createQuadPainter(ctx, { clips: slots }, quads.mem, f.clips[1], null, null, scale)
      function paint(key, lane, stride, draw) {
        const part = lane.parts.get(key)
        if (!part) return
        const v = lane.mem
        for (let i = part[0]; i < part[0] + part[1]; i++) {
          const p = i * stride
          if (lane === quads) { quad(p, v.getUint32(p + 36, true)); continue }
          ctx.save()
          let ix = v.getUint32(p + 48, true)
          if (lane === pictures) {
            const flags = v.getUint32(p + 60, true)
            ix = flags & QUAD_CLIP_INDEX ? flags >>> 16 : NO_CLIP
            if (ix === NO_CLIP) clip(ctx, floats(v, p + 16, 4))
          }
          if (ix !== NO_CLIP) clip(ctx, clips.slice(ix * 8, ix * 8 + 4), clips.slice(ix * 8 + 4, ix * 8 + 8))
          draw(ctx, v, p)
          ctx.restore()
        }
      }
      let run = 0
      for (const key of keys) {
        paint(key, quads, STRIDE.quad, quad)
        paint(key, tris, STRIDE.tri, triangle)
        paint(key, pictures, STRIDE.image, image)
        paint(key, strokes, STRIDE.stroke, stroke)
        while (runs[run]?.[0] === key) {
          ctx.save()
          text.run(mem, runs[run++][1], f.text[0], f.text[1], clips, f.clips[1])
          ctx.restore()
        }
      }
      done()
      return true
    },
  }
}
