// The kit's Android host is written for 64-bit. These give it the same view of 32-bit Android.
#include <android/native_window.h>
#include <jni.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
typedef uint64_t u64; typedef int64_t i64;
#define P(x) ((void *)(uintptr_t)(x))
#define U(x) ((u64)(uintptr_t)(x))

typedef struct { int32_t width, height, stride, format; u64 data; uint32_t reserved[6]; } wide_buffer;
int b32_ANativeWindow_lock(u64 win, wide_buffer *out, u64 dirty) {
    ANativeWindow_Buffer b; int rc = ANativeWindow_lock(P(win), &b, P(dirty));
    if (!rc) *out = (wide_buffer){ b.width, b.height, b.stride, b.format, U(b.bits), {0} };
    return rc;
}
int pthread_cond_timedwait_monotonic_np(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);
int b32_pthread_cond_timedwait_monotonic_np(u64 cv, u64 mu, const i64 *until) {
    struct timespec t = { (time_t)until[0], (long)until[1] };
    return pthread_cond_timedwait_monotonic_np(P(cv), P(mu), &t);
}

// The kit's text code: handles are pointers and lengths are 64-bit in C.
void ui_text_android_vm(u64); void *ui_text_create(float); void ui_text_set_scale(void *, float); void ui_text_begin_frame(void *); void ui_text_destroy(void *);
void ui_measure_forget_text(const void *); void *ui_text_atlas(const void *); void *ui_text_colors(const void *);
bool ui_text_take_dirty(void *, uint32_t *, uint32_t *), ui_text_take_colors(void *, uint32_t *, uint32_t *);
bool ui_text_register_face(void *, uint32_t, const void *, u64, uint32_t), ui_text_font_metrics(void *, float, uint32_t, float *);
void ui_measure_note_face(const void *, uint32_t, const void *, u64, uint32_t, bool);
float ui_text_measure(void *, float, const void *, u64, float, uint32_t, const void *, u64);
uint32_t ui_text_shape(void *, const void *, uint32_t, const void *, u64, bool, void *, uint32_t, uint32_t, void *, uint32_t *, uint32_t, uint32_t);
void b32_ui_text_android_vm(u64 vm) { ui_text_android_vm(vm); }
// Blood takes 64-bit lengths, so this build keeps FreeType and HarfBuzz.
void b32_ui_text_letters(u64 place, u64 draw) { (void)place; (void)draw; }
u64 b32_ui_text_create(float s) { return U(ui_text_create(s)); }
void b32_ui_text_set_scale(u64 t, float s) { ui_text_set_scale(P(t), s); }
void b32_ui_text_begin_frame(u64 t) { ui_text_begin_frame(P(t)); }
void b32_ui_text_destroy(u64 t) { ui_text_destroy(P(t)); }
void b32_ui_measure_forget_text(u64 t) { ui_measure_forget_text(P(t)); }
u64 b32_ui_text_atlas(u64 t) { return U(ui_text_atlas(P(t))); }
u64 b32_ui_text_colors(u64 t) { return U(ui_text_colors(P(t))); }
bool b32_ui_text_take_dirty(u64 t, uint32_t *a, uint32_t *b) { return ui_text_take_dirty(P(t), a, b); }
bool b32_ui_text_take_colors(u64 t, uint32_t *a, uint32_t *b) { return ui_text_take_colors(P(t), a, b); }
bool b32_ui_text_register_face(u64 t, uint32_t f, const void *s, uint32_t n, uint32_t w) { return ui_text_register_face(P(t), f, s, n, w); }
bool b32_ui_text_font_metrics(u64 t, float z, uint32_t f, float *out) { return ui_text_font_metrics(P(t), z, f, out); }
void b32_ui_measure_note_face(u64 t, uint32_t f, const void *s, uint32_t n, uint32_t w, bool ok) { ui_measure_note_face(P(t), f, s, n, w, ok); }
float b32_ui_text_measure(u64 t, float k, const void *s, uint32_t n, float z, uint32_t w, const void *f, uint32_t m) { return ui_text_measure(P(t), k, s, n, z, w, f, m); }
uint32_t b32_ui_text_shape(u64 t, const void *run, uint32_t n, const void *s, uint32_t len, bool over, void *out, uint32_t at, uint32_t cap, void *clips, uint32_t *count, uint32_t limit, uint32_t original) {
    return ui_text_shape(P(t), run, n, s, len, over, out, at, cap, clips, count, limit, original);
}

// The bridge walks JNIEnv as a table of 64-bit slots. Only the app thread uses it.
static JNIEnv *env;
static u64 slots[232];
static u64 wide_env[1];
static uint8_t j_check(u64 e) { return (*env)->ExceptionCheck(env); }
static void j_describe(u64 e) { (*env)->ExceptionDescribe(env); }
static void j_clear(u64 e) { (*env)->ExceptionClear(env); }
static jint j_push(u64 e, jint n) { return (*env)->PushLocalFrame(env, n); }
static u64 j_pop(u64 e, u64 r) { return U((*env)->PopLocalFrame(env, P(r))); }
static u64 j_method(u64 e, u64 c, const char *n, const char *s) { return U((*env)->GetStaticMethodID(env, P(c), n, s)); }
static void j_void(u64 e, u64 c, u64 m, const jvalue *a) { (*env)->CallStaticVoidMethodA(env, P(c), P(m), a); }
static uint8_t j_bool(u64 e, u64 c, u64 m, const jvalue *a) { return (*env)->CallStaticBooleanMethodA(env, P(c), P(m), a); }
static u64 j_object(u64 e, u64 c, u64 m, const jvalue *a) { return U((*env)->CallStaticObjectMethodA(env, P(c), P(m), a)); }
static u64 j_array(u64 e, jint n) { return U((*env)->NewByteArray(env, n)); }
static jint j_length(u64 e, u64 a) { return (*env)->GetArrayLength(env, P(a)); }
static void j_put(u64 e, u64 a, jint at, jint n, const jbyte *b) { (*env)->SetByteArrayRegion(env, P(a), at, n, b); }
static jint j_vm(u64 e, u64 *vm) { JavaVM *own = NULL; jint rc = (*env)->GetJavaVM(env, &own); *vm = U(own); return rc; }
static void j_get(u64 e, u64 a, jint at, jint n, jbyte *b) { (*env)->GetByteArrayRegion(env, P(a), at, n, b); }

void wide_Java_moe_quill_nativeui_BloodView_runApp(u64, u64);
void wide_Java_moe_quill_nativeui_BloodView_event(u64, u64, int, int, int, int);
void wide_Java_moe_quill_nativeui_BloodView_window(u64, u64, u64, int, int, float);
JNIEXPORT void Java_moe_quill_nativeui_BloodView_runApp(JNIEnv *e, jclass c) {
    env = e;
    slots[16] = U(j_describe); slots[17] = U(j_clear); slots[19] = U(j_push); slots[20] = U(j_pop);
    slots[113] = U(j_method); slots[116] = U(j_object); slots[119] = U(j_bool); slots[143] = U(j_void);
    slots[171] = U(j_length); slots[176] = U(j_array); slots[200] = U(j_get); slots[208] = U(j_put); slots[219] = U(j_vm); slots[228] = U(j_check);
    wide_env[0] = U(slots);
    wide_Java_moe_quill_nativeui_BloodView_runApp(U(wide_env), U(c));
}
JNIEXPORT void Java_moe_quill_nativeui_BloodView_event(JNIEnv *e, jclass c, jint k, jint m, jint a, jint b) {
    wide_Java_moe_quill_nativeui_BloodView_event(U(e), U(c), k, m, a, b);
}
JNIEXPORT void Java_moe_quill_nativeui_BloodView_window(JNIEnv *e, jclass c, jobject s, jint w, jint h, jfloat k) {
    wide_Java_moe_quill_nativeui_BloodView_window(U(e), U(c), U(s), w, h, k);
}
