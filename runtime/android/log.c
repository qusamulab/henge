/* liblog: Android log calls go to os_log, stderr and the host's sink. */
#define _DARWIN_C_SOURCE
#include "../shim.h"
#include "henge/henge.h"

#include <os/log.h>
#include <stdint.h>
#include <stdio.h>

#define ANDROID_LOG_WARN 5
#define ANDROID_LOG_ERROR 6

static void (*g_log_sink)(int, const char *, const char *, void *);
static void *g_log_sink_user;

void henge_set_log_sink(void (*sink)(int, const char *, const char *, void *), void *user)
{
    g_log_sink_user = user;
    __atomic_store_n(&g_log_sink, sink, __ATOMIC_RELEASE);
}

static void log_emit(int prio, const char *tag, const char *msg)
{
    void (*sink)(int, const char *, const char *, void *) = __atomic_load_n(&g_log_sink, __ATOMIC_ACQUIRE);
    if (sink)
        sink(prio, tag ? tag : "", msg, g_log_sink_user);
    os_log_type_t type = prio >= ANDROID_LOG_ERROR ? OS_LOG_TYPE_ERROR
                         : prio >= ANDROID_LOG_WARN ? OS_LOG_TYPE_DEFAULT
                                                    : OS_LOG_TYPE_INFO;
    os_log_with_type(OS_LOG_DEFAULT, type, "%{public}s: %{public}s", tag ? tag : "", msg);
    fprintf(stderr, "[%s] %s\n", tag ? tag : "", msg);
}

void henge_log_message(int priority, const char *tag, const char *message)
{
    log_emit(priority, tag, message ? message : "");
}

/* __android_log_print is variadic: see shim_printf.c for how its arguments are recovered. */
static int shim_log_print(int prio, const char *tag, const char *fmt, uint64_t a3, uint64_t a4, uint64_t a5,
                          uint64_t a6, uint64_t a7, double d0, double d1, double d2, double d3, double d4,
                          double d5, double d6, double d7, uint64_t s0, uint64_t s1, uint64_t s2, uint64_t s3,
                          uint64_t s4, uint64_t s5, uint64_t s6, uint64_t s7, uint64_t s8, uint64_t s9,
                          uint64_t s10, uint64_t s11)
{
    const uint64_t ints[] = {a3, a4, a5, a6, a7}, stack[] = {s0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11};
    const double fps[] = {d0, d1, d2, d3, d4, d5, d6, d7};
    char buf[1024];
    hr_format(buf, sizeof buf, fmt, ints, 5, fps, stack);
    log_emit(prio, tag, buf);
    return 1;
}

static int shim_log_write(int prio, const char *tag, const char *text)
{
    log_emit(prio, tag, text);
    return 1;
}

#define E HR_SHIM
const struct hr_shim_entry hr_shim_log[] = {
    E("__android_log_print", shim_log_print),
    E("__android_log_write", shim_log_write),
};
#undef E
const size_t hr_shim_log_count = sizeof hr_shim_log / sizeof hr_shim_log[0];
