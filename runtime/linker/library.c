/* Finding libraries: DT_NEEDED / dlopen names, the library path, and the host hook that converts
 * and signs an ELF file on demand. linker.c links what is found here. */
#include "image.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* ---- names ---- */

static const char *const k_system_libs[] = {
    "libc.so",     "libm.so",       "libdl.so",      "liblog.so",       "libandroid.so",
    "libEGL.so",   "libGLESv1_CM.so", "libGLESv2.so", "libGLESv3.so",   "libOpenSLES.so",
    "libaaudio.so", "libz.so",      "libstdc++.so",  "libjnigraphics.so", "libvulkan.so",
    "libmediandk.so", "libnativewindow.so", "libcamera2ndk.so", "libsync.so",
};

static const char *basename_of(const char *p)
{
    const char *b = strrchr(p, '/');
    return b ? b + 1 : p;
}

int hr_is_system_lib(const char *name)
{
    name = basename_of(name);
    for (size_t i = 0; i < sizeof k_system_libs / sizeof k_system_libs[0]; i++)
        if (strcmp(name, k_system_libs[i]) == 0)
            return 1;
    return 0;
}

int henge_is_system_library(const char *name) { return name && hr_is_system_lib(name); }

/* Length of the stem of an Android library name: "libfoo.so" / "libfoo.so.1" -> "libfoo". */
static size_t stem_len(const char *name)
{
    const char *so = strstr(name, ".so");
    return so && (so[3] == 0 || so[3] == '.') ? (size_t)(so - name) : strlen(name);
}

/* An already linked image for a DT_NEEDED / dlopen name: by soname, else by file stem
 * (libfoo.so matches .../libfoo.dylib). */
static henge_image *find_linked(const char *name)
{
    name = basename_of(name);
    size_t n = stem_len(name);
    for (henge_image *im = hr_images; im; im = im->next)
        if (im->soname && strcmp(im->soname, name) == 0)
            return im;
    for (henge_image *im = hr_images; im; im = im->next) {
        const char *b = basename_of(im->path);
        if (n > 0 && strncmp(b, name, n) == 0 && b[n] == '.')
            return im;
    }
    return NULL;
}

/* ---- search path and the ELF preparation hook ---- */

static char g_libpath[4096];
static henge_elf_prepare g_prepare;
static void *g_prepare_user;

void henge_set_elf_prepare(henge_elf_prepare prepare, void *user)
{
    hr_lock();
    g_prepare = prepare;
    g_prepare_user = user;
    hr_unlock();
}

void henge_set_library_path(const char *dirs)
{
    hr_lock();
    snprintf(g_libpath, sizeof g_libpath, "%s", dirs ? dirs : "");
    hr_unlock();
}

/* Finds <dir>/<stem>.dylib along the library path. */
static int search_path(const char *name, char *out)
{
    size_t n = stem_len(name);
    for (const char *d = g_libpath; *d;) {
        size_t dl = strcspn(d, ":");
        if (dl > 0 && dl + n + 8 < PATH_MAX) {
            snprintf(out, PATH_MAX, "%.*s/%.*s.dylib", (int)dl, d, (int)n, name);
            if (access(out, R_OK) == 0)
                return 0;
            snprintf(out, PATH_MAX, "%.*s/%s", (int)dl, d, name);
            if (access(out, R_OK) == 0) return 0;
        }
        d += dl;
        if (*d == ':')
            d++;
    }
    return -1;
}

/* ---- loading ---- */

/* If path is an unconverted ELF file, replaces it with the host hook's converted, signed dylib. */
static int prepare_elf(char path[PATH_MAX], char *err, size_t errlen)
{
    unsigned char magic[4] = {0};
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        (void)read(fd, magic, sizeof magic);
        close(fd);
    }
    if (memcmp(magic, "\177ELF", 4) != 0)
        return 0;
    if (!g_prepare)
        return hr_fail(err, errlen, "%s: ELF conversion/signing hook is not installed", path);
    char converted[PATH_MAX] = {0};
    if (g_prepare(path, converted, sizeof converted, g_prepare_user, err, errlen))
        return -1;
    if (!memchr(converted, 0, sizeof converted) || !converted[0])
        return hr_fail(err, errlen, "ELF conversion hook returned an invalid path");
    memcpy(path, converted, sizeof converted);
    return 0;
}

henge_image *hr_load_locked(const char *name, char *err, size_t errlen)
{
    char path[PATH_MAX];
    if (strchr(name, '/')) {
        snprintf(path, sizeof path, "%s", name);
        size_t len = strlen(path);
        /* An Android path to libfoo.so: use the converted libfoo.dylib next to it. */
        if (len > 3 && strcmp(path + len - 3, ".so") == 0 && len + 3 < sizeof path &&
            access(path, R_OK) != 0)
            memcpy(path + len - 3, ".dylib", 7);
    } else {
        henge_image *im = find_linked(name);
        if (im)
            return im;
        if (search_path(name, path) != 0) {
            hr_fail(err, errlen, "%s: not found in the henge library path", name);
            return NULL;
        }
    }
    if (prepare_elf(path, err, errlen) != 0)
        return NULL;
    if (!dlopen(path, RTLD_NOW | RTLD_LOCAL)) {
        hr_fail(err, errlen, "dlopen %s: %s", path, dlerror());
        return NULL;
    }
    return hr_link_locked(path, err, errlen);
}

henge_image *henge_load(const char *name, char *err, size_t errlen)
{
    if (err && errlen)
        err[0] = '\0';
    if (!name) {
        hr_fail(err, errlen, "name is NULL");
        return NULL;
    }
    hr_lock();
    henge_image *im = hr_load_locked(name, err, errlen);
    hr_unlock();
    return im;
}
