/* bionic compatibility shim: the printf / scanf family, which is variadic, and the standard streams.
 *
 * AAPCS64 passes variadic arguments like fixed ones: integers in x3.. (after the named ones), doubles
 * in v0..v7, the overflow on the stack. Darwin's va_list instead holds everything in order on the
 * stack. So the variadic shims declare the arguments as fixed parameters (x registers, then d0..d7,
 * then stack slots), and build_slots walks the format string to put them back in call order in an
 * array that is a valid Darwin va_list. Limits: no long double, at most 8 doubles in registers plus
 * STACK_SLOTS on the stack.
 */
#define _DARWIN_C_SOURCE
#include "../linux.h"
#include "../shim.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SLOTS 40

/* An AAPCS64 va_list (what Android code passes to vsnprintf and friends). */
struct hr_aapcs_va_list {
    uint8_t *stack;
    uint8_t *gr_top;
    uint8_t *vr_top;
    int32_t gr_offs;
    int32_t vr_offs;
};

/* Where the variadic arguments of one call were passed. */
struct hr_vargs {
    struct hr_aapcs_va_list *list; /* if set, read from it instead of the register / stack arrays */
    const uint64_t *ints;
    size_t nints, ipos;
    const double *fps;
    size_t nfps, fpos;
    const uint64_t *stack;
    size_t nstack, spos;
};

static uint64_t take_int(struct hr_vargs *v)
{
    if (v->list) {
        struct hr_aapcs_va_list *l = v->list;
        uint64_t x;
        if (l->gr_offs < 0) {
            memcpy(&x, l->gr_top + l->gr_offs, 8);
            l->gr_offs += 8;
        } else {
            memcpy(&x, l->stack, 8);
            l->stack += 8;
        }
        return x;
    }
    if (v->ipos < v->nints)
        return v->ints[v->ipos++];
    return v->spos < v->nstack ? v->stack[v->spos++] : 0;
}

static uint64_t take_fp(struct hr_vargs *v)
{
    if (v->list) {
        struct hr_aapcs_va_list *l = v->list;
        uint64_t x;
        if (l->vr_offs < 0) {
            memcpy(&x, l->vr_top + l->vr_offs, 8);
            l->vr_offs += 16;
        } else {
            memcpy(&x, l->stack, 8);
            l->stack += 8;
        }
        return x;
    }
    if (v->fpos < v->nfps) {
        uint64_t bits;
        memcpy(&bits, &v->fps[v->fpos++], sizeof bits);
        return bits;
    }
    return v->spos < v->nstack ? v->stack[v->spos++] : 0;
}

/* Fills slots (a Darwin va_list image) with the arguments the format consumes, in order.
 * scanf_mode: every conversion takes a pointer, so floating-point conversions use integer slots. */
static size_t build_slots(const char *fmt, struct hr_vargs *v, uint64_t *slots, int scanf_mode)
{
    size_t n = 0;
    for (const char *p = fmt; *p && n < MAX_SLOTS - 2; p++) {
        if (*p != '%')
            continue;
        p++;
        if (*p == '%')
            continue;
        if (scanf_mode && *p == '*') { /* assignment suppression: no argument */
            while (*p && !strchr("diouxXeEfFgGaAcspn[", *p)) p++;
            if (*p == '[') while (*p && *p != ']') p++;
            if (!*p) break;
            continue;
        }
        while (*p && strchr("-+ #0'", *p)) p++;
        if (*p == '*') { slots[n++] = take_int(v); p++; } else while (isdigit((unsigned char)*p)) p++;
        if (*p == '.') {
            p++;
            if (*p == '*') { slots[n++] = take_int(v); p++; } else while (isdigit((unsigned char)*p)) p++;
        }
        while (*p && strchr("hlLzjtq", *p)) p++;
        if (!*p)
            break;
        if (scanf_mode && *p == '[') { /* %[...]: skip the set */
            p++;
            if (*p == '^') p++;
            if (*p == ']') p++;
            while (*p && *p != ']') p++;
            slots[n++] = take_int(v);
            if (!*p) break;
            continue;
        }
        if (!scanf_mode && strchr("eEfFgGaA", *p))
            slots[n++] = take_fp(v);
        else if (strchr("diouxXcspneEfFgGaA", *p))
            slots[n++] = take_int(v);
    }
    return n;
}

/* ---- the Darwin calls, given Android's arguments ---- */

/* n == SIZE_MAX means "unbounded", as sprintf. */
static int format_to_buffer(char *buf, size_t n, const char *fmt, struct hr_vargs *v)
{
    uint64_t slots[MAX_SLOTS] = {0};
    build_slots(fmt, v, slots, 0);
    va_list ap = (va_list)slots;
    int saved = hr_errno_begin();
    int result = n == SIZE_MAX ? vsprintf(buf, fmt, ap) : vsnprintf(buf, n, fmt, ap);
    hr_errno_end(saved);
    return result;
}

static int format_to_file(FILE *f, const char *fmt, struct hr_vargs *v)
{
    uint64_t slots[MAX_SLOTS] = {0};
    build_slots(fmt, v, slots, 0);
    int saved = hr_errno_begin();
    int result = vfprintf(f, fmt, (va_list)slots);
    hr_errno_end(saved);
    return result;
}

static int scan_string(const char *str, const char *fmt, struct hr_vargs *v)
{
    uint64_t slots[MAX_SLOTS] = {0};
    build_slots(fmt, v, slots, 1);
    int saved = hr_errno_begin();
    int result = vsscanf(str, fmt, (va_list)slots);
    hr_errno_end(saved);
    return result;
}

/* ---- variadic functions ---- */

#define STACK_SLOTS 12
#define FP_REGS d0, d1, d2, d3, d4, d5, d6, d7
#define FP_PARAMS double d0, double d1, double d2, double d3, double d4, double d5, double d6, double d7
#define STACK_PARAMS uint64_t s0, uint64_t s1, uint64_t s2, uint64_t s3, uint64_t s4, uint64_t s5, uint64_t s6, \
                     uint64_t s7, uint64_t s8, uint64_t s9, uint64_t s10, uint64_t s11
#define STACK_ARGS s0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11

int hr_format(char *buf, size_t n, const char *fmt, const uint64_t *ints, size_t nints, const double *fps,
              const uint64_t *stack)
{
    struct hr_vargs v = {.ints = ints, .nints = nints, .fps = fps, .nfps = 8, .stack = stack, .nstack = STACK_SLOTS};
    return format_to_buffer(buf, n, fmt, &v);
}

static int shim_snprintf(char *buf, size_t n, const char *fmt, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6,
                         uint64_t a7, FP_PARAMS, STACK_PARAMS)
{
    const uint64_t ints[] = {a3, a4, a5, a6, a7}, stack[] = {STACK_ARGS};
    const double fps[] = {FP_REGS};
    return hr_format(buf, n, fmt, ints, 5, fps, stack);
}

static int shim_sprintf(char *buf, const char *fmt, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6,
                        uint64_t a7, FP_PARAMS, STACK_PARAMS)
{
    const uint64_t ints[] = {a2, a3, a4, a5, a6, a7}, stack[] = {STACK_ARGS};
    const double fps[] = {FP_REGS};
    return hr_format(buf, SIZE_MAX, fmt, ints, 6, fps, stack);
}

static int shim_printf(const char *fmt, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6,
                       uint64_t a7, FP_PARAMS, STACK_PARAMS)
{
    const uint64_t ints[] = {a1, a2, a3, a4, a5, a6, a7}, stack[] = {STACK_ARGS};
    const double fps[] = {FP_REGS};
    struct hr_vargs v = {.ints = ints, .nints = 7, .fps = fps, .nfps = 8, .stack = stack, .nstack = STACK_SLOTS};
    return format_to_file(stdout, fmt, &v);
}

static int shim_sscanf(const char *str, const char *fmt, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5,
                       uint64_t a6, uint64_t a7, STACK_PARAMS)
{
    const uint64_t ints[] = {a2, a3, a4, a5, a6, a7}, stack[] = {STACK_ARGS};
    struct hr_vargs v = {.ints = ints, .nints = 6, .stack = stack, .nstack = STACK_SLOTS};
    return scan_string(str, fmt, &v);
}

/* ---- v* functions: Android's va_list is a struct, Darwin's a pointer ---- */

static int format_list(char *buf, size_t n, const char *fmt, struct hr_aapcs_va_list *ap)
{
    struct hr_vargs v = {.list = ap};
    return format_to_buffer(buf, n, fmt, &v);
}

static int shim_vsnprintf(char *buf, size_t n, const char *fmt, struct hr_aapcs_va_list *ap)
{
    return format_list(buf, n, fmt, ap);
}

static int shim_vsprintf(char *buf, const char *fmt, struct hr_aapcs_va_list *ap)
{
    return format_list(buf, SIZE_MAX, fmt, ap);
}

static int shim_vasprintf(char **out, const char *fmt, struct hr_aapcs_va_list *ap)
{
    struct hr_aapcs_va_list copy = *ap;
    int n = format_list(NULL, 0, fmt, &copy);
    if (n < 0)
        return -1;
    *out = malloc((size_t)n + 1);
    if (!*out) {
        hr_set_errno(L_ENOMEM);
        return -1;
    }
    return format_list(*out, (size_t)n + 1, fmt, ap);
}

static int shim_vsscanf(const char *str, const char *fmt, struct hr_aapcs_va_list *ap)
{
    struct hr_vargs v = {.list = ap};
    return scan_string(str, fmt, &v);
}

/* swprintf: format as UTF-8 with the narrow engine, then widen. %s takes char* in both. */
static int shim_swprintf(wchar_t *dst, size_t n, const wchar_t *wfmt, uint64_t a3, uint64_t a4, uint64_t a5,
                         uint64_t a6, uint64_t a7, FP_PARAMS, STACK_PARAMS)
{
    const uint64_t ints[] = {a3, a4, a5, a6, a7}, stack[] = {STACK_ARGS};
    const double fps[] = {FP_REGS};
    char fmt[512], out[2048];
    size_t k = 0;
    for (; wfmt[k] && k < sizeof fmt - 1; k++) fmt[k] = wfmt[k] < 0x80 ? (char)wfmt[k] : '?';
    fmt[k] = 0;
    int len = hr_format(out, sizeof out, fmt, ints, 5, fps, stack);
    if (len < 0 || (size_t)len >= n || (size_t)len >= sizeof out)
        return -1;
    for (int i = 0; i <= len; i++) dst[i] = (unsigned char)out[i];
    return len;
}

/* ---- stdio streams: bionic's stdin / stdout / stderr are &__sF[0..2] ---- */

static unsigned char hr_sF[1024]; /* only the addresses matter */

FILE *hr_file(void *f)
{
    size_t off = (size_t)((unsigned char *)f - hr_sF);
    if (off >= sizeof hr_sF)
        return f; /* a real FILE* from fopen */
    return off < 76 ? stdin : off < 228 ? stdout : stderr; /* tolerant of sizeof(FILE) in 136..152 */
}

/* ---- calls on a FILE*, mapped by hr_file ---- */

static int shim_feof(void *f) { return feof(hr_file(f)); }
static int shim_ferror(void *f) { return ferror(hr_file(f)); }
static void shim_setbuf(void *f, char *b) { setbuf(hr_file(f), b); }

static int shim_fprintf(void *f, const char *fmt, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6,
                        uint64_t a7, FP_PARAMS, STACK_PARAMS)
{
    const uint64_t ints[] = {a2, a3, a4, a5, a6, a7}, stack[] = {STACK_ARGS};
    const double fps[] = {FP_REGS};
    struct hr_vargs v = {.ints = ints, .nints = 6, .fps = fps, .nfps = 8, .stack = stack, .nstack = STACK_SLOTS};
    return format_to_file(hr_file(f), fmt, &v);
}

static int shim_vfprintf(void *f, const char *fmt, struct hr_aapcs_va_list *ap)
{
    struct hr_vargs v = {.list = ap};
    return format_to_file(hr_file(f), fmt, &v);
}

/* __android_log_print lives in android/log.c and formats through hr_format. */

#define E HR_SHIM
const struct hr_shim_entry hr_shim_printf[] = {
    E("vsnprintf", shim_vsnprintf),
    E("vsprintf", shim_vsprintf),
    E("vasprintf", shim_vasprintf),
    E("vsscanf", shim_vsscanf),
    E("swprintf", shim_swprintf),
    E("snprintf", shim_snprintf),
    E("sprintf", shim_sprintf),
    E("printf", shim_printf),
    E("sscanf", shim_sscanf),
    E("feof", shim_feof),
    E("ferror", shim_ferror),
    E("setbuf", shim_setbuf),
    E("fprintf", shim_fprintf),
    E("vfprintf", shim_vfprintf),
    E("__sF", hr_sF),
};
#undef E
const size_t hr_shim_printf_count = sizeof hr_shim_printf / sizeof hr_shim_printf[0];
