// Draws the kit in the windows Nako Platform opens. The renderer and scene live in linux_host.
#define _GNU_SOURCE
#include <math.h>
#include <stdatomic.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/mman.h>
#include <unistd.h>
#include "measure_linux.h"
#include "../../../../platform/window/shell/drawing.h"
#if UI_LINUX_HAS_SHELL
#include <xcb/xcb.h>
#include <wayland-client.h>
#endif

// A library using only kit layout or measurement can link without linux_host.
// The callbacks are one unit: never create a window with a partial host.
#pragma weak nako_linux_open
#pragma weak nako_linux_png
extern uint32_t nako_linux_png(const char *path, const uint32_t *pixels, uint64_t count, uint32_t w, uint32_t h);
#pragma weak nako_linux_close
#pragma weak nako_linux_damage
extern void nako_linux_damage(uint64_t handle, uint32_t *rect, uint64_t count);
#pragma weak nako_linux_patch
extern uint64_t nako_linux_patch(uint64_t host, uint64_t id, const uint8_t *rgba, uint64_t len, uint64_t w, uint64_t h,
                              uint64_t x, uint64_t y, uint64_t right, uint64_t bottom);
#pragma weak nako_linux_image
#pragma weak nako_linux_show
#pragma weak nako_linux_vulkan
#pragma weak nako_linux_prefer_cpu
extern uint64_t nako_linux_open(uint32_t kind, uint64_t display, uint64_t window);
extern void nako_linux_close(uint64_t handle);
extern uint32_t nako_linux_vulkan(void);
extern void nako_linux_prefer_cpu(uint64_t handle, uint32_t on);
extern uint32_t nako_linux_image(uint64_t handle, uint64_t id, const uint8_t *, uint64_t, uint64_t w, uint64_t h);
extern uint32_t nako_linux_show(uint64_t handle, uint64_t font, uint32_t w, uint32_t h,
    float scale, float effective, uint32_t light, float side, const QuadInst *, uint64_t,
    const TriInst *, uint64_t, const IconRun *, uint64_t, const TextRun *, uint64_t,
    const uint8_t *, uint64_t, const StrokeInst *, uint64_t, const ImageInst *, uint64_t,
    const ClipRect *, uint64_t, uint32_t *, uint64_t);

static _Atomic bool prefer_cpu;

struct UiGpu {
    uint64_t handle;
    UiSurface surface;
    UiText *text;
    uint32_t w, h, pw, ph;
    float scale;
    bool software, ready;
    _Atomic bool exposed;
    uint32_t *pixels;
    uint32_t last_quads, last_runs, last_strokes, last_images;
};

UiGpu *ui_gpu_create(const UiSurface *surface, uint32_t w, uint32_t h, float scale) {
    if (!nako_linux_open || !nako_linux_close || !nako_linux_image || !nako_linux_show || !nako_linux_prefer_cpu) return NULL;
    UiGpu *g = calloc(1, sizeof(*g));
    if (!g) return NULL;
    if (surface) g->surface = *surface;
    uint64_t window = g->surface.kind == UI_SURFACE_XCB ? g->surface.xcb_window : (uintptr_t)g->surface.wl_surface;
    g->handle = nako_linux_open(g->surface.kind, (uintptr_t)g->surface.display, window);
    g->text = ui_text_create(scale);
    if (!g->handle || !g->text) { ui_gpu_destroy(g); return NULL; }
    ui_gpu_resize(g, w, h, scale);
    return g;
}

void ui_gpu_destroy(UiGpu *g) {
    if (!g) return;
    if (g->handle) nako_linux_close(g->handle);
#if UI_LINUX_MEASURE_DIRECT_HB
    ui_measure_forget_text(g->text);
#endif
    if (g->text) ui_text_destroy(g->text);
    free(g->pixels);
    free(g);
}

void ui_gpu_resize(UiGpu *g, uint32_t w, uint32_t h, float scale) {
    if (!g) return;
    g->w = w; g->h = h; g->scale = scale;
    g->ready = false;
    ui_text_set_scale(g->text, scale);
}

UiText *ui_gpu_text(UiGpu *g) { return g ? g->text : NULL; }
bool ui_gpu_register_face(UiGpu *g, uint32_t face, const uint8_t *spec, uint64_t len, uint32_t weight) {
    if (!g) return false;
    bool ok = ui_text_register_face(g->text, face, spec, len, weight);
#if UI_LINUX_MEASURE_DIRECT_HB
    ui_measure_note_face(g->text, face, spec, len, weight, ok);
#endif
    return ok;
}

uint32_t ui_gpu_upload_image(UiGpu *g, uint32_t id, const uint8_t *rgba, uint64_t len, uint32_t w, uint32_t h) {
    return g && rgba && w && h ? nako_linux_image(g->handle, id, rgba, len, w, h) : 0;
}
uint64_t ui_gpu_patch(UiGpu *g, uint64_t id, const uint8_t *rgba, uint64_t len, uint64_t w, uint64_t h,
                              uint64_t x, uint64_t y, uint64_t right, uint64_t bottom) {
    return nako_linux_patch ? nako_linux_patch(g->handle, id, rgba, len, w, h, x, y, right, bottom) : 0;
}
void ui_gpu_release_image(UiGpu *g, uint32_t id) {
    if (g && id) nako_linux_image(g->handle, id, NULL, 0, 0, 0);
}

// Copy CPU pixels only if the renderer could not present with Vulkan.
static bool blit(UiGpu *g) {
    if (g->surface.kind == UI_SURFACE_HEADLESS) return true;
#if UI_LINUX_HAS_SHELL
    uint32_t rect[4] = {0, 0, g->pw, g->ph};
    bool exposed = atomic_exchange(&g->exposed, false);
    if (g->ready && !exposed && nako_linux_damage) nako_linux_damage(g->handle, rect, 4);
    if (rect[2] > g->pw || rect[3] > g->ph || rect[0] > rect[2] || rect[1] > rect[3]) return false;
    uint32_t left = rect[0], top = rect[1], w = rect[2] - left, h = rect[3] - top;
    if (!w || !h) return true;
    if (g->surface.kind == UI_SURFACE_XCB) {
        xcb_connection_t *c = g->surface.display;
        xcb_window_t win = g->surface.xcb_window;
        xcb_gcontext_t gc = xcb_generate_id(c);
        xcb_create_gc(c, gc, win, 0, NULL);
        // XCB expects tight rows. Pack a small rectangle rather than sending the window.
        uint32_t *packed = w < g->pw ? malloc(4ull*w*h) : NULL;
        if (packed) {
            for (uint32_t i = 0; i < h; ++i)
                memcpy(packed + w*i, g->pixels + g->pw*(top+i) + left, 4ull*w);
        } else { left = 0; w = g->pw; }
        const uint32_t *pixels = packed ? packed : g->pixels + g->pw*top;
        uint32_t rows = (xcb_get_maximum_request_length(c) - 16) / w;
        for (uint32_t y = 0; rows && y < h; y += rows) {
            uint32_t n = h-y < rows ? h-y : rows;
            xcb_put_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, win, gc, w, n, left, top+y, 0, g->surface.xcb_depth,
                          4*w*n, (const uint8_t *)(pixels + w*y));
        }
        free(packed);
        xcb_free_gc(c, gc);
        return rows && xcb_flush(c) > 0;
    }
    if (g->surface.kind == UI_SURFACE_WAYLAND && g->surface.shm) {
        size_t n = 4ull*g->pw*g->ph;
        int fd = memfd_create("ui-frame", MFD_CLOEXEC);
        if (fd < 0) return false;
        if (write(fd, g->pixels, n) != (ssize_t)n) { close(fd); return false; }
        struct wl_shm_pool *pool = wl_shm_create_pool(g->surface.shm, fd, (int)n);
        close(fd);
        if (!pool) return false;
        struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, g->pw, g->ph, 4*g->pw, WL_SHM_FORMAT_ARGB8888);
        wl_shm_pool_destroy(pool);
        if (!buffer) return false;
        struct wl_surface *surface = g->surface.wl_surface;
        wl_surface_attach(surface, buffer, 0, 0);
        wl_surface_damage(surface, 0, 0, INT32_MAX, INT32_MAX);
        wl_surface_commit(surface);
        wl_buffer_destroy(buffer);
        return true;
    }
#endif
    return false;
}

uint64_t ui_gpu_render_scene(UiGpu *g, const TriInst *tris, uint32_t tn, const QuadInst *quads, uint32_t qn,
    const IconRun *icons, uint32_t ic, const TextRun *runs, uint32_t rn, const uint8_t *bytes, uint64_t len,
    const StrokeInst *strokes, uint32_t sn, const ImageInst *images, uint32_t in, const ClipRect *clips, uint32_t cn,
    float side, float effective, bool light) {
    if (!g || (!quads && qn) || (!tris && tn) || (!icons && ic) || (!runs && rn) || (!bytes && len) ||
        (!strokes && sn) || (!images && in) || (!clips && cn)) return 0;
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    float pw = roundf(g->w*g->scale), ph = roundf(g->h*g->scale);
    if (!(pw >= 1 && pw <= 16384 && ph >= 1 && ph <= 16384)) return 0;
    if (pw != g->pw || ph != g->ph) {
        free(g->pixels);
        g->pixels = NULL;
        g->pw = pw; g->ph = ph;
    }
    if (!g->pixels) g->pixels = calloc((size_t)g->pw*g->ph, 4);
    if (!g->pixels) return 0;
    g->last_quads = qn; g->last_runs = rn; g->last_strokes = sn; g->last_images = in;
    nako_linux_prefer_cpu(g->handle, prefer_cpu);
    uint32_t result = nako_linux_show(g->handle, (uintptr_t)g->text, g->w, g->h, g->scale, effective, light, side,
        quads, qn, tris, tn, icons, ic, runs, rn, bytes, len, strokes, sn, images, in, clips, cn, g->pixels, g->pw*g->ph);
    if (!g->software) g->ready = false;
    g->software = result == 2;
    g->ready = result == 1 || (g->software && blit(g));
    if (!g->ready) return 0;
    clock_gettime(CLOCK_MONOTONIC, &end);
    return 1 + ((end.tv_sec-start.tv_sec)*1000000000ll + end.tv_nsec-start.tv_nsec)/1000;
}

void ui_gpu_show_again(UiGpu *g) { if (g) atomic_store(&g->exposed, true); }
bool ui_gpu_skipped(const UiGpu *g) { return !g || !g->ready; }
uint64_t ui_gpu_renderer(const UiGpu *g) { return !g || !g->ready ? 0 : g->software || g->surface.kind == UI_SURFACE_HEADLESS ? UI_RENDER_CPU : UI_RENDER_VULKAN; }
uint64_t blood_ui_renderers(void) { return UI_RENDER_CPU | (nako_linux_vulkan && nako_linux_vulkan() ? UI_RENDER_VULKAN : 0u); }
uint64_t blood_ui_set_renderer(uint64_t kind) { prefer_cpu = kind == UI_RENDER_CPU; return 1; }
bool ui_gpu_on_cpu(const UiGpu *g) { return g && g->software; }
void ui_gpu_print_last(const UiGpu *g) {
    printf("  last frame: %u quads, %u text runs, %u strokes, %u images\n", g->last_quads, g->last_runs, g->last_strokes, g->last_images);
}

uint64_t ui_gpu_read_pixels(UiGpu *g, uint8_t *dst, uint64_t cap) {
    if (!g || !g->ready || g->surface.kind != UI_SURFACE_HEADLESS) return 0;
    if (!cap) return ((uint64_t)g->pw << 32) | g->ph;
    size_t n = 4ull*g->pw*g->ph;
    if (!dst || cap < n) return 0;
    memcpy(dst, g->pixels, n);
    return n;
}

bool ui_gpu_save_png(UiGpu *g, const char *path) {
    return path && nako_linux_png && ui_gpu_read_pixels(g, NULL, 0) &&
        nako_linux_png(path, g->pixels, (uint64_t)g->pw*g->ph, g->pw, g->ph);
}

// The part of WindowHost that draws. Each call borrows the window from the shell.
uint64_t blood_ui_capabilities(void) {
    uint64_t caps = ui_shell_capabilities();
    return caps ? caps | UI_CAP_TRIS : 0;
}

typedef struct {
    const QuadInst *quads; const TriInst *tris; const IconRun *icons; const TextRun *runs; const uint8_t *text;
    const StrokeInst *strokes; const ImageInst *images; const ClipRect *clips;
    uint64_t text_len;
    uint32_t qn, tn, ic, rn, sn, in, cn;
    float side;
} Scene;
static uint32_t count(uint64_t n) { return n < UINT32_MAX ? (uint32_t)n : UINT32_MAX; }
static uint64_t draw_scene(UiGpu *g, float scale, bool light, void *ctx) {
    const Scene *s = ctx;
    return ui_gpu_render_scene(g, s->tris, s->tn, s->quads, s->qn, s->icons, s->ic, s->runs, s->rn, s->text, s->text_len,
        s->strokes, s->sn, s->images, s->in, s->clips, s->cn, s->side, scale, light);
}
uint64_t blood_ui_present_frame(
    uint64_t host, const QuadInst *quads, uint64_t quad_count, const TriInst *tris, uint64_t tri_count,
    const IconRun *icons, uint64_t icon_count, const TextRun *runs, uint64_t run_count,
    const uint8_t *text, uint64_t text_len, const StrokeInst *strokes, uint64_t stroke_count,
    const ImageInst *images, uint64_t image_count, const ClipRect *clips, uint64_t clip_count,
    uint64_t flags, uint64_t sidebar_w_milli
) {
    Scene s = {
        .quads = quads, .tris = tris, .icons = icons, .runs = runs, .text = text, .strokes = strokes, .images = images, .clips = clips,
        .text_len = text_len, .qn = count(quad_count), .tn = count(tri_count), .ic = count(icon_count), .rn = count(run_count),
        .sn = count(stroke_count), .in = count(image_count), .cn = count(clip_count), .side = (float)sidebar_w_milli / 256.0f,
    };
    return ui_shell_present(host, flags, s.side, draw_scene, &s);
}

typedef struct { const uint8_t *bytes, *family; uint64_t len, family_len, id; float size, *out; } TextCall;
static uint64_t add_font(UiGpu *g, float scale, bool light, void *ctx) {
    (void)scale; (void)light;
    const TextCall *t = ctx;
    return ui_gpu_register_face(g, (uint32_t)(t->id & 255u), t->bytes, t->len, (uint32_t)(t->id >> 8));
}
uint64_t blood_ui_font(uint64_t host, uint64_t face, const uint8_t *spec, uint64_t len, uint64_t weight) {
    if (face > 255u) return 0;
    TextCall t = { .bytes = spec, .len = len, .id = face | (weight > 3u ? 3u : weight) << 8 };
    return ui_shell_with_drawing(host, add_font, &t);
}
static uint64_t measure(UiGpu *g, float scale, bool light, void *ctx) {
    (void)light;
    const TextCall *t = ctx;
    *t->out = ui_text_measure(g->text, scale, t->bytes, t->len, t->size, (uint32_t)t->id, t->family, t->family_len);
    return 1;
}
float blood_ui_measure_text(uint64_t host, const uint8_t *text, uint64_t len, float size, uint64_t weight, const uint8_t *family, uint64_t family_len) {
    float width = 0;
    TextCall t = { .bytes = text, .len = len, .size = size, .id = weight < UI_FACE_SLOTS ? weight : 0u, .family = family, .family_len = family_len, .out = &width };
    ui_shell_with_drawing(host, measure, &t);
    return width;
}
static uint64_t metrics(UiGpu *g, float scale, bool light, void *ctx) {
    (void)scale; (void)light;
    const TextCall *t = ctx;
    float m[4] = { 0 };
    if (!ui_text_font_metrics(g->text, t->size, (uint32_t)t->id, m)) return 0;
    memcpy(t->out, m, sizeof m);
    return 4;
}
uint64_t blood_ui_font_metrics(uint64_t host, float size, uint64_t face, float *out, uint64_t cap) {
    if (!out || cap < 4u || face > UINT32_MAX) return 0;
    TextCall t = { .size = size, .id = face, .out = out };
    return ui_shell_with_drawing(host, metrics, &t);
}
// Linux has no native caret map, so the kit measures the line itself.
uint64_t blood_ui_field_offsets(uint64_t host, const uint8_t *text, uint64_t len, float size, uint64_t face, const uint64_t *bytes, uint64_t n, float *out, uint64_t cap) {
    (void)host; (void)text; (void)len; (void)size; (void)face; (void)bytes; (void)n; (void)out; (void)cap; return 0;
}
uint64_t blood_ui_font_features(uint64_t host, uint64_t face, const uint8_t *features, uint64_t len) { (void)host; (void)face; (void)features; (void)len; return 0; }

typedef struct { const uint8_t *rgba; uint8_t *out; uint64_t id, len, w, h, x, y, right, bottom; } PictureCall;
static uint64_t upload(UiGpu *g, float scale, bool light, void *ctx) {
    (void)scale; (void)light;
    const PictureCall *p = ctx;
    return ui_gpu_upload_image(g, (uint32_t)p->id, p->rgba, p->len, (uint32_t)p->w, (uint32_t)p->h);
}
uint64_t blood_ui_image(uint64_t host, uint64_t id, const uint8_t *rgba, uint64_t len, uint64_t w, uint64_t h) {
    if (id > UINT32_MAX || w > UINT32_MAX || h > UINT32_MAX) return 0;
    PictureCall p = { .rgba = rgba, .id = id, .len = len, .w = w, .h = h };
    return ui_shell_with_drawing(host, upload, &p);
}
static uint64_t release(UiGpu *g, float scale, bool light, void *ctx) {
    (void)scale; (void)light;
    ui_gpu_release_image(g, *(const uint32_t *)ctx);
    return 1;
}
uint64_t blood_ui_image_release(uint64_t host, uint64_t id) {
    if (!id || id > UINT32_MAX) return 0;
    uint32_t image = (uint32_t)id;
    return ui_shell_with_drawing(host, release, &image);
}
static uint64_t patch(UiGpu *g, float scale, bool light, void *ctx) {
    (void)scale; (void)light;
    const PictureCall *p = ctx;
    return ui_gpu_patch(g, p->id, p->rgba, p->len, p->w, p->h, p->x, p->y, p->right, p->bottom);
}
uint64_t blood_ui_image_patch(uint64_t host, uint64_t id, const uint8_t *rgba, uint64_t len, uint64_t w, uint64_t h, uint64_t x, uint64_t y, uint64_t right, uint64_t bottom) {
    PictureCall p = { .rgba = rgba, .id = id, .len = len, .w = w, .h = h, .x = x, .y = y, .right = right, .bottom = bottom };
    return ui_shell_with_drawing(host, patch, &p);
}
static uint64_t save(UiGpu *g, float scale, bool light, void *ctx) { (void)scale; (void)light; return ui_gpu_save_png(g, ctx); }
uint64_t blood_ui_screenshot(uint64_t host, const uint8_t *path, uint64_t len) {
    char name[4096];
    if (!path || !len || len >= sizeof(name) || memchr(path, 0, len)) return 0;
    memcpy(name, path, len);
    name[len] = 0;
    return ui_shell_with_drawing(host, save, name);
}
static uint64_t read_back(UiGpu *g, float scale, bool light, void *ctx) {
    (void)scale; (void)light;
    const PictureCall *p = ctx;
    return ui_gpu_read_pixels(g, p->out, p->len);
}
uint64_t blood_ui_read_pixels(uint64_t host, uint8_t *dst, uint64_t cap) {
    PictureCall p = { .out = dst, .len = cap };
    return ui_shell_with_drawing(host, read_back, &p);
}
static uint64_t drawn_by(UiGpu *g, float scale, bool light, void *ctx) { (void)scale; (void)light; (void)ctx; return ui_gpu_renderer(g); }
uint64_t blood_ui_renderer(uint64_t host) { return ui_shell_with_drawing(host, drawn_by, NULL); }

// Linux has none of these.
uint64_t blood_ui_gpu_fence(uint64_t host, uint64_t token) { (void)host; (void)token; return 0; }
uint64_t blood_ui_set_glass(uint64_t host, const GlassKnobs *knobs, uint64_t n) { (void)host; (void)knobs; (void)n; return 0; }
uint64_t blood_ui_upload_external_pixels(uint64_t host, uint64_t slot, const uint8_t *pixels, uint64_t len, uint64_t w, uint64_t h, uint64_t row_bytes, uint64_t order) {
    (void)host; (void)slot; (void)pixels; (void)len; (void)w; (void)h; (void)row_bytes; (void)order; return 0;
}
uint64_t blood_ui_clear_external_texture(uint64_t host, uint64_t slot) { (void)host; (void)slot; return 0; }
uint64_t blood_ui_evict_icon(uint64_t host, const uint8_t *key, uint64_t len) { (void)host; (void)key; (void)len; return 0; }
uint64_t blood_ui_reload_shaders(uint64_t host, const uint8_t *source, uint64_t len) { (void)host; (void)source; (void)len; return 0; }
uint64_t blood_ui_shader_reload_status(uint64_t host, uint8_t *out, uint64_t cap) { (void)host; (void)out; (void)cap; return 0; }
