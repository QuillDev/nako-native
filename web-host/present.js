// The part of the kit's window that draws, with Nako Renderer.
export function createPresent(draw, host, memory) {
  const { words, floats } = host
  return {
    blood_ui_renderers: () => 0n, blood_ui_renderer: () => 0n, blood_ui_set_renderer: () => 1n,
    blood_ui_font: (h, face, p, n) => { draw.text.face(Number(face), words(p, n).split('/').pop().replace('.ttf', '')); return 1n },
    blood_ui_font_metrics: (h, pt, face, p, n) => { if (n < 4) return 0n; draw.text.scale(devicePixelRatio); floats(p, draw.text.metrics(Number(face), pt)); return 4n },
    blood_ui_measure_text: (h, p, n, pt, face) => { draw.text.scale(devicePixelRatio); return draw.text.measure(Number(face), pt, words(p, n)) },
    blood_ui_image: (h, id, p, n, w, t) => BigInt(draw.image(Number(id), new Uint8Array(memory().buffer, p >>> 0, n >>> 0), Number(w), Number(t))),
    blood_ui_image_release: (h, id) => { host.releaseImage(Number(id)); draw.release(Number(id)); return 1n },
    blood_ui_present_frame(h, ...a) {
      const lane = i => [a[i * 2] >>> 0, a[i * 2 + 1] >>> 0]
      return host.present(a[16], (w, t, ratio, ready) =>
        draw.frame(memory().buffer, { quads: lane(0), tris: lane(1), runs: lane(3), text: lane(4), strokes: lane(5), images: lane(6), clips: lane(7) }, w, t, ratio, ready))
    },
  }
}
