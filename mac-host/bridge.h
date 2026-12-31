#pragma once
#import <Cocoa/Cocoa.h>
#include "../window/host/shell/mac/ui_abi.h"
#include "../platform/window/shell/drawing.h"

// No native code owns a Blood pointer. The handle names a thread-local box.
uint64_t mac_frame_open(uint64_t layer);
void mac_frame_close(uint64_t handle);
void mac_frame_prefer_cpu(uint64_t handle, uint32_t on);
uint64_t mac_frame_renderer(uint64_t handle);
uint64_t mac_frame_image(uint64_t handle, uint64_t id, const uint8_t *rgba, uint64_t len,
                         uint64_t width, uint64_t height, uint64_t stride, uint32_t bgra);
uint64_t mac_frame_patch(uint64_t host, uint64_t id, const uint8_t *rgba, uint64_t len, uint64_t w, uint64_t h,
                              uint64_t x, uint64_t y, uint64_t right, uint64_t bottom);
void mac_frame_forget(uint64_t handle, uint64_t id);
uint32_t mac_frame_present(uint64_t handle, UiGpu *ctx, uint32_t w, uint32_t h, float scale,
    float sidebar, const QuadInst *, uint64_t, const TriInst *, uint64_t,
    const IconRun *, uint64_t, const TextRun *, uint64_t, const uint8_t *, uint64_t,
    const StrokeInst *, uint64_t, const ImageInst *, uint64_t, const ClipRect *, uint64_t);

uint64_t mac_frame_read(uint64_t handle, uint8_t *dst, uint64_t len);

@class FontBook;
struct UiGpu {
    uint64_t handle;
    uint32_t w, h;
    float scale;
    bool headless;
    uint32_t quads, icons, runs, strokes, images;
    FontBook *book;
};
FontBook *font_book(void);
void begin_text(FontBook *, float scale);

bool add_face(UiGpu *g, uint32_t face, const uint8_t *spec, uint64_t len, uint32_t weight);
bool face_features(UiGpu *g, uint32_t face, const uint8_t *spec, uint64_t len);
uint64_t field_offsets(UiGpu *g, const uint8_t *text, uint64_t len, float size, uint64_t face, const uint64_t *bytes, uint64_t count, float *out, uint64_t cap);
float measure_text(UiGpu *g, const uint8_t *text, uint64_t len, float size, uint32_t face, const uint8_t *family, uint64_t family_len);
bool font_metrics(UiGpu *g, float size, uint32_t face, float out[4]);
uint64_t evict_icon(UiGpu *g, const uint8_t *key, uint64_t len);
