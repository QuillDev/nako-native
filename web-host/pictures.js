import { paintMark } from './kit-render.js'

// Each window owns its decoded images. Never share a private URL across sessions.
export function createPictures(redraw) {
  const sources = new Map()
  let revision = 0, closed = false
  function lookup(src) {
    if (!src) return { state: 'missing' }
    let item = sources.get(src)
    if (!item) {
      const image = new Image()
      item = { image, state: 'loading' }
      sources.set(src, item)
      // A tainted canvas cannot be read back for the GPU atlas.
      image.crossOrigin = 'anonymous'
      image.src = src
      image.decode().then(() => { item.state = 'ready' }, () => { item.state = 'missing' }).then(() => {
        if (closed) return
        revision++
        redraw()
      })
    }
    return item
  }
  return {
    get revision() { return revision },
    close() { closed = true; sources.clear() },
    paint(ctx, text, ink, w, h) {
      ctx.save()
      paintMark(ctx, { text, ink, x: 0, y: 0, w, h }, lookup)
      ctx.restore()
    },
  }
}
