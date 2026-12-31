// Linux-specific C interface on top of the shared WindowHost ABI (../ui_host_abi.h):
// optional header probes, ELF .deplibs, and the text and drawing interfaces.
#pragma once
#if !defined(__clang__) && defined(__GNUC__)
#include <stdint.h>
#define blood_f32x4_defined
typedef float blood_f32x4 __attribute__((vector_size(16)));
#define blood_f32x2_defined
typedef float blood_f32x2 __attribute__((vector_size(8)));
#define blood_u32x4_defined
typedef uint32_t blood_u32x4 __attribute__((vector_size(16)));
#ifdef __FLT16_MANT_DIG__
#define blood_f16x4_defined
typedef _Float16 blood_f16x4 __attribute__((vector_size(8)));
#define blood_f16x2_defined
typedef _Float16 blood_f16x2 __attribute__((vector_size(4)));
#else
#define blood_f16x4_defined
typedef uint16_t blood_f16x4 __attribute__((vector_size(8)));
#define blood_f16x2_defined
typedef uint16_t blood_f16x2 __attribute__((vector_size(4)));
#endif
#endif
#include "ui_host_abi.h"

// Optional desktop headers: headless Linux hosts without -dev packages compile fail-closed stubs
// (NULL / 0 / false with errno = ENOSYS) instead of failing the whole batch at C compile time.
#if defined(__has_include)
#  if __has_include(<wayland-client.h>) && __has_include(<xcb/xcb.h>) && \
      __has_include(<xkbcommon/xkbcommon.h>) && __has_include(<xkbcommon/xkbcommon-keysyms.h>)
#    define UI_LINUX_HAS_SHELL 1
#  endif
#  if __has_include(<fontconfig/fontconfig.h>) && __has_include(<ft2build.h>) && \
      __has_include(<hb.h>) && __has_include(<hb-ft.h>)
#    define UI_LINUX_HAS_TEXT 1
#  endif
#endif
#ifndef UI_LINUX_HAS_SHELL
#  define UI_LINUX_HAS_SHELL 0
#endif
#ifndef UI_LINUX_HAS_TEXT
#  define UI_LINUX_HAS_TEXT 0
#endif

// On ELF (Clang or GCC), emit SHT_LLVM_DEPENDENT_LIBRARIES (0x6fff4c04) records only when the
// matching system headers were present above, so headless links never require desktop -dev libs.
// Numeric `%0x6fff4c04` is portable across x86_64, aarch64, and 32-bit ARM gas.
// Clang uses a pragma, since Blood can't reuse test results past inline assembly.
#if defined(__ELF__) && defined(__clang__)
#  define UI_LINUX_PRAGMA(text) _Pragma(#text)
#  define UI_LINUX_DEP_LIB(name) UI_LINUX_PRAGMA(comment(lib, name)) extern int ui_linux_deplib_unused(void)
#elif defined(__ELF__) && defined(__GNUC__)
#  define UI_LINUX_DEP_LIB(lib) \
     __asm__(".section .deplibs,\"MS\",%0x6fff4c04,1\n.asciz \"" lib "\"\n.previous")
#else
#  define UI_LINUX_DEP_LIB(lib) extern int ui_linux_deplib_unused(void)
#endif

#ifdef __cplusplus
extern "C" {
#endif

// TextRun.face slots 0..3 are the system sans at regular, medium, semibold and bold, 4 the system
// monospace, 5 light sans, 6 tabular-digits mono; from UI_FACE_USER on an app registers its own.
#define UI_FACE_MONO         4u
#define UI_FACE_LIGHT        5u
#define UI_FACE_TABULAR_MONO 6u
#define UI_FACE_USER         16u
#define UI_FACE_SLOTS   256u
// TextRun.align: bits 0..1 horizontal align (0..2), bit 2 trim cap, bit 3 banded (clip lane 1
// holds draw band), bits 4..5 backdrop polarity, bit 6 clip-indexed, bit 7 overlay.
#ifndef UI_RUN_ON_LIGHT
#define UI_RUN_ON_LIGHT 0x10u
#endif
#ifndef UI_RUN_ON_DARK
#define UI_RUN_ON_DARK  0x20u
#endif
#define UI_RUN_OVERLAY  0x80u
// QuadInst.flags, ImageInst.flags and StrokeInst.meta[2]: this bit puts the instance on the overlay layer.
#define UI_FLAG_OVERLAY 4u
#define UI_ATLAS_DIM    2048u
#define UI_COLORS_DIM   1024u
// The top two bits of GlyphInst.clip_ix, otherwise the backdrop polarity: this glyph is in the color sheet.
#define UI_GLYPH_EMOJI  3u
#define UI_NO_CLIP      0xFFFFFFFFu

// Text (text_linux.c): an R8 2048x2048 glyph atlas in 4 subpixel bins, rasterized
// by FreeType from the faces Fontconfig finds, shaped by HarfBuzz.
typedef struct UiText UiText;
UiText        *ui_text_create(float scale);
void           ui_text_destroy(UiText *t);
// A changed backing scale starts the atlas and every sized face over.
void           ui_text_set_scale(UiText *t, float scale);
// Starts the atlas over when the last frame filled it; call before a frame's first shape.
void           ui_text_begin_frame(UiText *t);
bool           ui_text_register_face(UiText *t, uint32_t face, const uint8_t *spec, uint64_t spec_len, uint32_t weight);
// Shapes the runs of one layer into glyphs from out[start], each glyph clipped by a rect this
// appends to clips; answers how many glyphs it wrote.
uint32_t       ui_text_shape(
    UiText *t,
    const TextRun *runs, uint32_t run_count,
    const uint8_t *text_bytes, uint64_t text_len,
    bool overlay,
    GlyphInst *out, uint32_t start, uint32_t cap,
    ClipRect *clips, uint32_t *clip_count, uint32_t clip_cap, uint32_t frame_clips
);
// Like ui_text_shape, filtering to runs with ui_run_band(tr) == (uint32_t)want_band when want_band >= 0.
uint32_t       ui_text_shape_band(
    UiText *t,
    const TextRun *runs, uint32_t run_count,
    const uint8_t *text_bytes, uint64_t text_len,
    bool overlay,
    GlyphInst *out, uint32_t start, uint32_t cap,
    ClipRect *clips, uint32_t *clip_count, uint32_t clip_cap, uint32_t frame_clips,
    int32_t want_band
);
// The atlas rows written since the last call, [*y0, *y1); false when there are none.
bool           ui_text_take_dirty(UiText *t, uint32_t *y0, uint32_t *y1);
const uint8_t *ui_text_atlas(const UiText *t);
// The same for the sheet of emoji, RGBA and UI_COLORS_DIM wide.
bool           ui_text_take_colors(UiText *t, uint32_t *y0, uint32_t *y1);
const uint8_t *ui_text_colors(const UiText *t);
float          ui_text_measure(UiText *t, float scale, const uint8_t *text, uint64_t text_len, float size_pt, uint32_t weight, const uint8_t *family, uint64_t family_len);
// out[0..4] = ascent, descent (positive), leading, cap height in points.
bool           ui_text_font_metrics(UiText *t, float size_pt, uint32_t face, float out[4]);

// The window side of a drawing is in Nako Platform's window/shell/drawing.h.
typedef struct UiGpu UiGpu;
// Every slice is copied inside the call; answers the encode and submit time in microseconds.
uint64_t ui_gpu_render_scene(
    UiGpu *g,
    const TriInst *tris, uint32_t tri_count,
    const QuadInst *quads, uint32_t quad_count,
    const IconRun *icons, uint32_t icon_count,
    const TextRun *runs, uint32_t run_count,
    const uint8_t *text_bytes, uint64_t text_len,
    const StrokeInst *strokes, uint32_t stroke_count,
    const ImageInst *images, uint32_t image_count,
    const ClipRect *clips, uint32_t clip_count,
    float sidebar_w_pt, float effective, bool light
);
// Which UI_RENDER_* drew the last frame, or 0.
uint64_t ui_gpu_renderer(const UiGpu *g);
bool     ui_gpu_register_face(UiGpu *g, uint32_t face, const uint8_t *spec, uint64_t spec_len, uint32_t weight);
uint64_t ui_gpu_patch(UiGpu *g, uint64_t id, const uint8_t *rgba, uint64_t len, uint64_t w, uint64_t h,
                              uint64_t x, uint64_t y, uint64_t right, uint64_t bottom);
uint32_t ui_gpu_upload_image(UiGpu *g, uint32_t image, const uint8_t *rgba, uint64_t len, uint32_t w, uint32_t h);
void     ui_gpu_release_image(UiGpu *g, uint32_t image);
UiText  *ui_gpu_text(UiGpu *g);
uint64_t ui_gpu_read_pixels(UiGpu *g, uint8_t *dst, uint64_t dst_cap);

#ifdef __cplusplus
}
#endif
