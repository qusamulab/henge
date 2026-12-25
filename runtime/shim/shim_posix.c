/* bionic compatibility shim: errno, file descriptor I/O, clocks, and process and system queries. */
#define _DARWIN_C_SOURCE
#include "../internal.h"
#include "../linux.h"
#include "../shim.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

/* ---- errno ---- */

/* Code reads errno through __errno(); the shims below store Linux values here. */
static _Thread_local int t_errno;

void hr_set_errno(int linux_errno)
{
    t_errno = linux_errno;
}

int hr_errno_begin(void)
{
    int saved = errno;
    errno = 0;
    return saved;
}

void hr_errno_end(int saved)
{
    if (errno)
        hr_set_errno(hr_errno_to_linux(errno));
    errno = saved;
}

static int *shim_errno(void)
{
    return &t_errno;
}

static const char *shim_strerror(int linux_errno)
{
    return strerror(hr_errno_from_linux(linux_errno));
}

static int shim_strerror_r(int linux_errno, char *buf, size_t len)
{
    int e = strerror_r(hr_errno_from_linux(linux_errno), buf, len);
    return e ? hr_errno_to_linux(e) : 0;
}

/* ---- fd I/O and time ---- */

/* Records a failed call's Darwin errno for Android code and passes the result through. */
static long note_errno(long r)
{
    if (r < 0)
        t_errno = hr_errno_to_linux(errno);
    return r;
}

static long shim_read(int fd, void *buf, size_t n)
{
    return note_errno(read(fd, buf, n));
}

static long shim_write(int fd, const void *buf, size_t n)
{
    return note_errno(write(fd, buf, n));
}

static int shim_close(int fd)
{
    return (int)note_errno(close(fd));
}

static int shim_pipe2(int fds[2], int linux_flags)
{
    if (pipe(fds) != 0)
        return (int)note_errno(-1);
    int flags = hr_oflags_from_linux(linux_flags);
    for (int i = 0; i < 2; i++) {
        if (flags & O_NONBLOCK)
            fcntl(fds[i], F_SETFL, fcntl(fds[i], F_GETFL) | O_NONBLOCK);
        if (flags & O_CLOEXEC)
            fcntl(fds[i], F_SETFD, FD_CLOEXEC);
    }
    return 0;
}

static int shim_pipe(int fds[2])
{
    return shim_pipe2(fds, 0);
}

/* Linux clock ids differ from Darwin's (linux.h). */
static int shim_clock_gettime(int linux_clock, struct timespec *ts)
{
    int clk = hr_clock_from_linux(linux_clock);
    if (clk < 0) {
        t_errno = L_EINVAL;
        return -1;
    }
    return (int)note_errno(clock_gettime((clockid_t)clk, ts));
}

static int shim_usleep(unsigned usec)
{
    return (int)note_errno(usleep(usec));
}

/* ---- sysconf, syscall, process info ---- */

/* bionic's _SC_* numbers (bits/sysconf.h). */
enum {
    BIONIC_SC_ARG_MAX = 0x00,
    BIONIC_SC_CLK_TCK = 0x06,
    BIONIC_SC_OPEN_MAX = 0x0b,
    BIONIC_SC_PAGESIZE = 0x27,
    BIONIC_SC_PAGE_SIZE = 0x28,
    BIONIC_SC_NPROCESSORS_CONF = 0x60,
    BIONIC_SC_NPROCESSORS_ONLN = 0x61,
    BIONIC_SC_PHYS_PAGES = 0x62,
    BIONIC_SC_AVPHYS_PAGES = 0x63,
};
#define PAGE_BYTES 16384

static long physical_pages(void)
{
    uint64_t mem = 0;
    size_t len = sizeof mem;
    sysctlbyname("hw.memsize", &mem, &len, NULL, 0);
    return (long)(mem / PAGE_BYTES);
}

static long shim_sysconf(int name)
{
    switch (name) {
    case BIONIC_SC_ARG_MAX: return 262144;
    case BIONIC_SC_CLK_TCK: return 100;
    case BIONIC_SC_OPEN_MAX: return 1024;
    case BIONIC_SC_PAGESIZE:
    case BIONIC_SC_PAGE_SIZE: return PAGE_BYTES;
    case BIONIC_SC_NPROCESSORS_CONF:
    case BIONIC_SC_NPROCESSORS_ONLN: return sysconf(_SC_NPROCESSORS_ONLN);
    case BIONIC_SC_PHYS_PAGES: return physical_pages();
    case BIONIC_SC_AVPHYS_PAGES: return physical_pages() / 2; /* an estimate */
    default: hr_set_errno(L_EINVAL); return -1;
    }
}

static long shim_syscall(long nr, long a0, long a1, long a2, long a3, long a4, long a5)
{
    long r = hr_syscall(a0, a1, a2, a3, a4, a5, nr);
    if (r < 0) {
        hr_set_errno((int)-r);
        return -1;
    }
    return r;
}

static unsigned long shim_getauxval(unsigned long type)
{
    (void)type;
    return 0; /* no hwcaps: compiler runtimes fall back to the baseline instructions */
}

static int shim_property_get(const char *name, char *value)
{
    (void)name;
    value[0] = 0;
    return 0;
}

/* openlog, syslog and closelog: Android programs log through liblog. */
static void shim_noop(void) {}

static void shim_set_abort_message(const char *msg)
{
    (void)msg;
}

#define E HR_SHIM
const struct hr_shim_entry hr_shim_posix[] = {
    E("__errno", shim_errno),
    E("strerror", shim_strerror),
    E("clock_gettime", shim_clock_gettime),
    E("usleep", shim_usleep),
    E("read", shim_read),
    E("write", shim_write),
    E("close", shim_close),
    E("pipe", shim_pipe),
    E("pipe2", shim_pipe2),
    E("sysconf", shim_sysconf),
    E("syscall", shim_syscall),
    E("getauxval", shim_getauxval),
    E("__system_property_get", shim_property_get),
    E("android_set_abort_message", shim_set_abort_message),
    E("openlog", shim_noop),
    E("syslog", shim_noop),
    E("closelog", shim_noop),
    E("strerror_r", shim_strerror_r),
};
#undef E
const size_t hr_shim_posix_count = sizeof hr_shim_posix / sizeof hr_shim_posix[0];
