// Presents 32-bit Bionic to Blood as 64-bit arm64 Linux: wide addresses, sizes, times and records.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
typedef uint64_t u64; typedef int64_t i64;
#define P(x) ((void *)(uintptr_t)(x))
typedef struct { i64 sec, nsec; } wide_time;
static struct timespec narrow(const wide_time *w) {
    struct timespec t = { w->sec > INT32_MAX ? INT32_MAX : (time_t)w->sec, (long)w->nsec };
    return t;
}
int b32_clock_gettime(int id, wide_time *out) {
    struct timespec t; int rc = clock_gettime(id, &t);
    if (!rc) { out->sec = t.tv_sec; out->nsec = t.tv_nsec; }
    return rc;
}
int b32_nanosleep(const wide_time *req, wide_time *rem) {
    struct timespec a = narrow(req), b = {0, 0}; int rc = nanosleep(&a, &b);
    if (rem) { rem->sec = b.tv_sec; rem->nsec = b.tv_nsec; }
    return rc;
}
int b32_getrlimit(int what, struct rlimit64 *out) { return getrlimit64(what, out); }
u64 b32_mmap(u64 at, u64 n, int prot, int flags, int fd, u64 off) {
    if (n > UINT32_MAX) { errno = ENOMEM; return ~0ull; }
    void *p = mmap64(P(at), (size_t)n, prot, flags, fd, (off64_t)off);
    return p == MAP_FAILED ? ~0ull : (u64)(uintptr_t)p;
}
// C calls back with one 32-bit argument; a Blood callback reads a 64-bit one.
typedef struct { u64 (*fn)(u64); void *arg; } thread_start;
static void *thread_main(void *p) {
    thread_start s = *(thread_start *)p; free(p);
    return P(s.fn((uintptr_t)s.arg));
}
int b32_pthread_create(u64 *out, const void *attr, u64 (*fn)(u64), void *arg) {
    thread_start *s = malloc(sizeof *s); if (!s) return EAGAIN;
    *s = (thread_start){ fn, arg };
    pthread_t t; int rc = pthread_create(&t, attr, thread_main, s);
    if (rc) free(s); else *out = (u64)(uintptr_t)t;
    return rc;
}
#define KEYS 8
static void (*key_fn[KEYS])(u64); static _Atomic int key_count;
#define D(i) static void key_end##i(void *v) { key_fn[i]((uintptr_t)v); }
D(0) D(1) D(2) D(3) D(4) D(5) D(6) D(7)
static void (*const key_end[KEYS])(void *) = { key_end0, key_end1, key_end2, key_end3, key_end4, key_end5, key_end6, key_end7 };
int b32_pthread_key_create(pthread_key_t *key, void (*fn)(u64)) {
    if (!fn) return pthread_key_create(key, NULL);
    int i = key_count++; if (i >= KEYS) return EAGAIN;
    key_fn[i] = fn;
    return pthread_key_create(key, key_end[i]);
}
int b32_uname(struct utsname *out) {
    int rc = uname(out);
    if (!rc) strcpy(out->machine, "aarch64");
    return rc;
}
// arm64's 128-byte struct stat, in words.
int b32_fstat(int fd, u64 *w) {
    struct stat s; int rc = fstat(fd, &s);
    if (rc) return rc;
    memset(w, 0, 128);
    w[0] = s.st_dev; w[1] = s.st_ino; w[2] = s.st_mode | (u64)s.st_nlink << 32;
    w[3] = s.st_uid | (u64)s.st_gid << 32; w[4] = s.st_rdev; w[6] = s.st_size;
    w[7] = (uint32_t)s.st_blksize; w[8] = s.st_blocks;
    w[9] = s.st_atim.tv_sec; w[10] = s.st_atim.tv_nsec; w[11] = s.st_mtim.tv_sec;
    w[12] = s.st_mtim.tv_nsec; w[13] = s.st_ctim.tv_sec; w[14] = s.st_ctim.tv_nsec;
    return 0;
}
int b32_open_wide(u64 path, int flags, ...) {
    va_list a; va_start(a, flags); int mode = va_arg(a, int); va_end(a);
    return open(P(path), flags, mode);
}
// The numbers are arm64's, or arm's own futex from the compiler. Anything else is absent.
i64 b32_syscall(i64 nr, ...) {
    if (nr != 98 && nr != 240) { errno = ENOSYS; return -1; }
    va_list a; va_start(a, nr);
    void *word = P(va_arg(a, u64)); int op = va_arg(a, int); int val = va_arg(a, int);
    const wide_time *w = va_arg(a, void *); va_end(a);
    struct timespec t; if (w) t = narrow(w);
    return syscall(SYS_futex, word, op, val, w ? &t : NULL, NULL, 0);
}
// Looked-up functions would be called with 64-bit arguments, so none are offered. No Vulkan yet.
u64 b32_dlopen(const char *name, int flags) { return 0; }
u64 b32_dlsym(u64 lib, const char *name) { return 0; }
u64 *b32_environ;
static u64 *widen(char **v, int n) {
    if (!n) while (v && v[n]) n++;
    u64 *w = calloc(n + 1, sizeof *w);
    for (int i = 0; i < n; i++) w[i] = (uintptr_t)v[i];
    return w;
}
__attribute__((constructor(101))) static void start(void) { b32_environ = widen(environ, 0); }
