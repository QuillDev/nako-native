// Draws the kit in the windows Nako Platform opens on macOS, and the part of WindowHost that draws.
#import <QuartzCore/CAMetalLayer.h>
#include <time.h>
#include "bridge.h"

static _Atomic bool prefer_cpu;

UiGpu *ui_gpu_create(const UiSurface *surface, uint32_t w, uint32_t h, float scale) {
    UiGpu *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    if (surface->layer) {
        CAMetalLayer *shown = (__bridge CAMetalLayer *)surface->layer;
        shown.opaque = NO;
        // Frames are in pixels. The shell sets this again only when the screen's scale changes.
        shown.contentsScale = scale;
    }
    g->handle = mac_frame_open((uintptr_t)surface->layer);
    if (!g->handle) { free(g); return NULL; }
    g->headless = !surface->layer;
    g->book = font_book();
    ui_gpu_resize(g, w, h, scale);
    return g;
}
void ui_gpu_destroy(UiGpu *g) {
    if (!g) return;
    mac_frame_close(g->handle);
    g->book = nil;
    free(g);
}
void ui_gpu_resize(UiGpu *g, uint32_t w, uint32_t h, float scale) {
    g->w = w;
    g->h = h;
    g->scale = scale;
}
void ui_gpu_print_last(const UiGpu *g) {
    printf("  last frame: %u quads, %u icons, %u text runs, %u strokes, %u images\n", g->quads, g->icons, g->runs, g->strokes, g->images);
}

static uint64_t read_pixels(UiGpu *m, uint8_t *dst, uint64_t cap) {
    uint32_t w = lroundf(m->w * m->scale), h = lroundf(m->h * m->scale);
    if (!cap) return ((uint64_t)w << 32) | h;
    uint64_t bytes = (uint64_t)w * h * 4;
    return m->headless && dst && cap >= bytes ? mac_frame_read(m->handle, dst, bytes) : 0;
}
// Saves only the window's own offscreen surface.
bool ui_gpu_save_png(UiGpu *m, const char *path) {
    if (!m || !m->headless || !path) return false;
    uint64_t size = read_pixels(m, NULL, 0);
    uint32_t w = size >> 32, h = (uint32_t)size;
    if (!w || !h || w > 16384 || h > 16384) return false;
    NSBitmapImageRep *image = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h
        bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
        bytesPerRow:4 * w bitsPerPixel:32];
    uint8_t *rgba = image.bitmapData;
    if (!read_pixels(m, rgba, 4ull * w * h)) return false;
    for (uint64_t i = 0; i < 4ull * w * h; i += 4) {
        uint8_t blue = rgba[i];
        rgba[i] = rgba[i + 2];
        rgba[i + 2] = blue;
    }
    NSData *png = [image representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return [png writeToFile:[NSString stringWithUTF8String:path] atomically:YES];
}

uint64_t blood_ui_capabilities(void) { return ui_shell_capabilities() | UI_CAP_TRIS | UI_CAP_ICONS | UI_CAP_EXTERNAL_TEX; }
// A window can't open here without Metal.
uint64_t blood_ui_renderers(void) { return UI_RENDER_METAL | UI_RENDER_CPU; }
uint64_t blood_ui_set_renderer(uint64_t kind) { prefer_cpu = kind == UI_RENDER_CPU; return 1; }

typedef uint64_t (^Use)(UiGpu *g);
static uint64_t use(UiGpu *g, float scale, bool light, void *ctx) {
    (void)scale; (void)light;
    @autoreleasepool { return ((__bridge Use)ctx)(g); }
}
// Borrows the window's drawing for one call.
static uint64_t with(uint64_t host, Use what) { return ui_shell_with_drawing(host, use, (__bridge void *)what); }

uint64_t blood_ui_renderer(uint64_t host) { return with(host, ^(UiGpu *g) { return g->headless ? 0 : mac_frame_renderer(g->handle); }); }

static uint32_t count(uint64_t n) { return n < UINT32_MAX ? (uint32_t)n : UINT32_MAX; }
uint64_t blood_ui_present_frame(
    uint64_t host, const QuadInst *quads, uint64_t quad_count, const TriInst *tris, uint64_t tri_count,
    const IconRun *icons, uint64_t icon_count, const TextRun *runs, uint64_t run_count,
    const uint8_t *text, uint64_t text_len, const StrokeInst *strokes, uint64_t stroke_count,
    const ImageInst *images, uint64_t image_count, const ClipRect *clips, uint64_t clip_count,
    uint64_t flags, uint64_t sidebar_w_milli
) {
    const uint32_t nq = count(quad_count), nt = count(tri_count), ni = count(icon_count), nr = count(run_count);
    const uint32_t ns = count(stroke_count), np = count(image_count), nc = count(clip_count);
    const float side = (float)sidebar_w_milli / 256.0f;
    flags &= ~UI_SHELL_HAS_OVERLAY;
    bool over = false;
    for (uint32_t i = 0; i < nq && !over; i++) over = quads[i].flags & 4u;
    for (uint32_t i = 0; i < nt && !over; i++) over = tris[i].meta[1] & 4u;
    for (uint32_t i = 0; i < ni && !over; i++) over = icons[i].kind & 128u;
    for (uint32_t i = 0; i < nr && !over; i++) over = runs[i].align & 128u;
    for (uint32_t i = 0; i < ns && !over; i++) over = strokes[i].meta[2] & 4u;
    for (uint32_t i = 0; i < np && !over; i++) over = images[i].flags & 4u;
    Use draw = ^uint64_t(UiGpu *g) {
        uint64_t start = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        g->quads = nq; g->icons = ni; g->runs = nr; g->strokes = ns; g->images = np;
        begin_text(g->book, g->scale);
        mac_frame_prefer_cpu(g->handle, prefer_cpu);
        if (!mac_frame_present(g->handle, g, g->w, g->h, g->scale, side, quads, nq, tris, nt, icons, ni,
                runs, nr, text, text_len, strokes, ns, images, np, clips, nc)) return 0;
        return MAX(1, (clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - start) / 1000);
    };
    return ui_shell_present(host, flags | (over ? UI_SHELL_HAS_OVERLAY : 0), side, use, (__bridge void *)draw);
}

uint64_t blood_ui_font(uint64_t host, uint64_t face, const uint8_t *spec, uint64_t len, uint64_t weight) {
    if (face > 255u) return 0;
    return with(host, ^uint64_t(UiGpu *g) { return add_face(g, (uint32_t)face, spec, len, (uint32_t)(weight > 3u ? 3u : weight)); });
}
uint64_t blood_ui_font_features(uint64_t host, uint64_t face, const uint8_t *features, uint64_t len) {
    if (face > 255u || (len && !features)) return 0;
    return with(host, ^uint64_t(UiGpu *g) { return face_features(g, (uint32_t)face, features, len); });
}
uint64_t blood_ui_field_offsets(uint64_t host, const uint8_t *text, uint64_t len, float size, uint64_t face, const uint64_t *bytes, uint64_t n, float *out, uint64_t cap) {
    return with(host, ^(UiGpu *g) { return field_offsets(g, text, len, size, face, bytes, n, out, cap); });
}
float blood_ui_measure_text(uint64_t host, const uint8_t *text, uint64_t len, float size, uint64_t weight, const uint8_t *family, uint64_t family_len) {
    __block float width = 0;
    if (weight <= UINT32_MAX) with(host, ^uint64_t(UiGpu *g) { width = measure_text(g, text, len, size, (uint32_t)weight, family, family_len); return 1; });
    return width;
}
uint64_t blood_ui_font_metrics(uint64_t host, float size, uint64_t face, float *out, uint64_t cap) {
    if (!out || cap < 4u || face > UINT32_MAX) return 0;
    return with(host, ^uint64_t(UiGpu *g) {
        float m[4] = { 0 };
        if (!font_metrics(g, size, (uint32_t)face, m)) return 0;
        memcpy(out, m, sizeof m);
        return 4;
    });
}

uint64_t blood_ui_image(uint64_t host, uint64_t id, const uint8_t *rgba, uint64_t len, uint64_t w, uint64_t h) {
    if (id > 256u || w > UINT32_MAX || h > UINT32_MAX || !rgba) return 0;
    return with(host, ^(UiGpu *g) { return mac_frame_image(g->handle, id, rgba, len, w, h, 4 * w, 0); });
}
uint64_t blood_ui_image_release(uint64_t host, uint64_t id) {
    if (!id || id > UINT32_MAX) return 0;
    return with(host, ^uint64_t(UiGpu *g) { if (id <= 256u) mac_frame_forget(g->handle, id); return 1; });
}
uint64_t blood_ui_image_patch(uint64_t host, uint64_t id, const uint8_t *rgba, uint64_t len, uint64_t w, uint64_t h, uint64_t x, uint64_t y, uint64_t right, uint64_t bottom) {
    return with(host, ^(UiGpu *g) { return mac_frame_patch(g->handle, id, rgba, len, w, h, x, y, right, bottom); });
}
uint64_t blood_ui_upload_external_pixels(uint64_t host, uint64_t slot, const uint8_t *pixels, uint64_t len, uint64_t w, uint64_t h, uint64_t row_bytes, uint64_t order) {
    if (!slot || slot > UI_MAX_EXTERNAL || w > UINT32_MAX || h > UINT32_MAX || order > 1u || !pixels) return 0;
    return with(host, ^uint64_t(UiGpu *g) { return mac_frame_image(g->handle, 256 + slot, pixels, len, w, h, row_bytes, (uint32_t)order) != 0; });
}
uint64_t blood_ui_clear_external_texture(uint64_t host, uint64_t slot) {
    if (!slot || slot > UI_MAX_EXTERNAL) return 0;
    return with(host, ^uint64_t(UiGpu *g) { mac_frame_forget(g->handle, 256 + slot); return 1; });
}
uint64_t blood_ui_evict_icon(uint64_t host, const uint8_t *key, uint64_t len) { return with(host, ^(UiGpu *g) { return evict_icon(g, key, len); }); }
uint64_t blood_ui_screenshot(uint64_t host, const uint8_t *path, uint64_t len) {
    if (!path || !len || len >= 4096u || memchr(path, 0, len)) return 0;
    return with(host, ^uint64_t(UiGpu *g) {
        char name[4096];
        memcpy(name, path, len);
        name[len] = 0;
        return ui_gpu_save_png(g, name);
    });
}
uint64_t blood_ui_read_pixels(uint64_t host, uint8_t *dst, uint64_t cap) { return with(host, ^(UiGpu *g) { return read_pixels(g, dst, cap); }); }

// The renderer takes no native GPU handles or shaders from the app, and its frames are never leased.
uint64_t blood_mac_set_external_texture(uint64_t host, uint64_t slot, uint64_t kind, uint64_t object, uint64_t flags) { return 0; }
uint64_t blood_ui_gpu_fence(uint64_t host, uint64_t token) { return 0; }
uint64_t blood_ui_reload_shaders(uint64_t host, const uint8_t *source, uint64_t len) { return 0; }
uint64_t blood_ui_shader_reload_status(uint64_t host, uint8_t *out, uint64_t cap) { return 0; }
