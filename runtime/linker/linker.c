/* henge mini linker. See docs/m1-elf-to-macho.md §5 and docs/architecture.md §5.
 *
 * dyld maps the converted dylib but performs no fixups. This file finds the image,
 * locates the original ELF headers inside it, loads DT_NEEDED dependencies (library.c),
 * applies the ELF dynamic relocations and runs the initializers.
 */
#include "image.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t g_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER; /* initializers may call henge_link */
henge_image *hr_images; /* load order (head = first loaded) */

int hr_fail(char *err, size_t errlen, const char *fmt, ...)
{
    if (err && errlen) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(err, errlen, fmt, ap);
        va_end(ap);
    }
    return -1;
}

void hr_lock(void)
{
    pthread_mutex_lock(&g_lock);
}

void hr_unlock(void)
{
    pthread_mutex_unlock(&g_lock);
}

henge_image *hr_image_for_addr(uintptr_t addr)
{
    for (henge_image *im = hr_images; im; im = im->next)
        if (addr >= im->base && addr < im->end)
            return im;
    return NULL;
}

typedef void (*init_fn)(int, char **, char **);

/* Checks the ELF header and fills im's program headers, address ranges and dynamic section.
 * *tls_ph is set if there is a PT_TLS. */
static int read_segments(henge_image *im, const char *path, uint64_t shift, const Elf64_Phdr **tls_ph,
                         char *err, size_t errlen)
{
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)im->base;
    if (eh->e_ident[0] != ELFMAG0 || memcmp(eh->e_ident + 1, "ELF", 3) != 0 ||
        eh->e_ident[4] != ELFCLASS64 || eh->e_ident[5] != ELFDATA2LSB ||
        eh->e_machine != EM_AARCH64 || eh->e_type != ET_DYN)
        return hr_fail(err, errlen, "%s: no arm64 ELF header at Mach-O header + 0x%llx", path,
                       (unsigned long long)shift);
    if (eh->e_phentsize != sizeof(Elf64_Phdr))
        return hr_fail(err, errlen, "%s: unexpected e_phentsize %u", path, eh->e_phentsize);

    im->phdr = (const Elf64_Phdr *)(im->base + eh->e_phoff);
    im->phnum = eh->e_phnum;
    uint64_t w_lo = UINT64_MAX, w_hi = 0;
    for (const Elf64_Phdr *ph = im->phdr; ph < im->phdr + im->phnum; ph++) {
        uint64_t end = ph->p_vaddr + ph->p_memsz;
        switch (ph->p_type) {
        case PT_DYNAMIC: im->dynamic = (const Elf64_Dyn *)(im->base + ph->p_vaddr); break;
        case PT_TLS: *tls_ph = ph; break;
        case PT_LOAD:
            if (im->base + end > im->end)
                im->end = im->base + end;
            if (ph->p_flags & PF_W) {
                if (ph->p_vaddr < w_lo) w_lo = ph->p_vaddr;
                if (end > w_hi) w_hi = end;
            }
            break;
        default: break;
        }
    }
    if (!im->dynamic)
        return hr_fail(err, errlen, "%s: no PT_DYNAMIC", path);
    if (w_hi > w_lo) {
        im->w_lo = im->base + w_lo;
        im->w_hi = im->base + w_hi;
    }
    return 0;
}

/* The dynamic-section entries only needed while linking (vaddrs and byte sizes; 0 = absent). */
struct dynamic_info {
    uint64_t rela, relasz, jmprel, pltrelsz, relr, relrsz, aps2, aps2sz;
    uint64_t init, init_array, init_arraysz;
};

/* Fills the symbol-table fields of im and *dyn, rejecting what the linker does not support. */
static int read_dynamic(henge_image *im, const char *path, struct dynamic_info *dyn, char *err, size_t errlen)
{
    uintptr_t base = im->base;
    uint64_t relaent = sizeof(Elf64_Rela), relrent = 8, pltrel = DT_RELA, soname = 0, flags = 0;
    int textrel = 0;
    for (const Elf64_Dyn *d = im->dynamic; d->d_tag != DT_NULL; d++) {
        switch (d->d_tag) {
        case DT_STRTAB: im->strtab = (const char *)(base + d->d_val); break;
        case DT_STRSZ: im->strsz = d->d_val; break;
        case DT_SYMTAB: im->symtab = (const Elf64_Sym *)(base + d->d_val); break;
        case DT_GNU_HASH: im->gnu_hash = (const uint32_t *)(base + d->d_val); break;
        case DT_HASH: im->hash = (const uint32_t *)(base + d->d_val); break;
        case DT_RELA: dyn->rela = d->d_val; break;
        case DT_RELASZ: dyn->relasz = d->d_val; break;
        case DT_RELAENT: relaent = d->d_val; break;
        case DT_JMPREL: dyn->jmprel = d->d_val; break;
        case DT_PLTRELSZ: dyn->pltrelsz = d->d_val; break;
        case DT_PLTREL: pltrel = d->d_val; break;
        case DT_RELR: case DT_ANDROID_RELR: dyn->relr = d->d_val; break;
        case DT_RELRSZ: case DT_ANDROID_RELRSZ: dyn->relrsz = d->d_val; break;
        case DT_RELRENT: case DT_ANDROID_RELRENT: relrent = d->d_val; break;
        case DT_INIT: dyn->init = d->d_val; break;
        case DT_INIT_ARRAY: dyn->init_array = d->d_val; break;
        case DT_INIT_ARRAYSZ: dyn->init_arraysz = d->d_val; break;
        case DT_SONAME: soname = d->d_val; break;
        case DT_FLAGS: flags = d->d_val; break;
        case 0x6ffffffb: im->global = (d->d_val & 2) != 0; break; /* DT_FLAGS_1 / DF_1_GLOBAL */
        case DT_TEXTREL: textrel = 1; break;
        case DT_ANDROID_RELA: dyn->aps2 = d->d_val; break;
        case DT_ANDROID_RELASZ: dyn->aps2sz = d->d_val; break;
        case DT_ANDROID_REL:
            return hr_fail(err, errlen, "%s: DT_ANDROID_REL (packed REL) is not used on arm64", path);
        default: break;
        }
    }
    if (textrel || (flags & DF_TEXTREL))
        return hr_fail(err, errlen, "%s: DT_TEXTREL not supported", path);
    if (!im->strtab || !im->symtab || (!im->gnu_hash && !im->hash))
        return hr_fail(err, errlen, "%s: missing DT_STRTAB/DT_SYMTAB/hash table", path);
    if (soname && soname < im->strsz)
        im->soname = im->strtab + soname;
    if ((dyn->relasz && relaent != sizeof(Elf64_Rela)) || (dyn->relrsz && relrent != 8))
        return hr_fail(err, errlen, "%s: unexpected relocation entry size", path);
    if (dyn->jmprel && dyn->pltrelsz && pltrel != DT_RELA)
        return hr_fail(err, errlen, "%s: DT_PLTREL is not DT_RELA", path);
    im->nsyms = im->hash ? im->hash[1] : 0; /* known from DT_HASH only; used for bounds checks */
    return 0;
}

/* DT_NEEDED: shim-backed system libraries, else converted images (loaded on demand). */
static int load_needed(henge_image *im, const char *path, char *err, size_t errlen)
{
    for (const Elf64_Dyn *d = im->dynamic; d->d_tag != DT_NULL; d++) {
        if (d->d_tag != DT_NEEDED)
            continue;
        if (d->d_val >= im->strsz)
            return hr_fail(err, errlen, "%s: bad DT_NEEDED", path);
        const char *needed = im->strtab + d->d_val;
        char sub[512];
        int system = hr_is_system_lib(needed);
        henge_image *dep = system ? NULL : hr_load_locked(needed, sub, sizeof sub);
        if (!system && !dep)
            return hr_fail(err, errlen, "%s: needed library %s: %s", path, needed, sub);
        henge_image **deps = realloc(im->deps, (im->ndeps + 1) * sizeof *deps);
        if (!deps)
            return hr_fail(err, errlen, "out of memory");
        im->deps = deps;
        im->deps[im->ndeps++] = dep;
    }
    return 0;
}

/* RELR first (RELATIVE only), then APS2, RELA and JMPREL; IRELATIVE entries in a last pass. */
static int relocate(henge_image *im, const struct dynamic_info *dyn, char *err, size_t errlen)
{
    if (dyn->relr && hr_apply_relr(im, (const uint64_t *)(im->base + dyn->relr), dyn->relrsz / 8, err, errlen))
        return -1;
    Elf64_Rela *packed = NULL;
    size_t npacked = 0;
    if (dyn->aps2 && hr_decode_aps2((const uint8_t *)(im->base + dyn->aps2), dyn->aps2sz, &packed, &npacked, err, errlen))
        return -1;
    const struct { const Elf64_Rela *entries; size_t count; } tables[] = {
        {packed, npacked},
        {dyn->rela ? (const Elf64_Rela *)(im->base + dyn->rela) : NULL, dyn->relasz / sizeof(Elf64_Rela)},
        {dyn->jmprel ? (const Elf64_Rela *)(im->base + dyn->jmprel) : NULL, dyn->pltrelsz / sizeof(Elf64_Rela)},
    };
    int rc = 0;
    for (int pass = 0; pass < 2 && rc == 0; pass++)
        for (size_t i = 0; i < sizeof tables / sizeof tables[0] && rc == 0; i++)
            if (tables[i].entries)
                rc = hr_apply_rela(im, tables[i].entries, tables[i].count, im->nsyms, pass, err, errlen);
    free(packed);
    return rc ? -1 : 0;
}

static void append_image(henge_image *im)
{
    henge_image **tail = &hr_images;
    while (*tail)
        tail = &(*tail)->next;
    *tail = im;
    hr_crash_register(im);
}

/* DT_INIT, then DT_INIT_ARRAY, with bionic's (argc, argv, envp) = (0, NULL, NULL). */
static void run_initializers(const henge_image *im, const struct dynamic_info *dyn)
{
    if (dyn->init)
        ((init_fn)(im->base + dyn->init))(0, NULL, NULL);
    if (!dyn->init_array)
        return;
    const uintptr_t *arr = (const uintptr_t *)(im->base + dyn->init_array);
    for (size_t i = 0; i < dyn->init_arraysz / sizeof(uintptr_t); i++)
        if (arr[i] != 0 && arr[i] != (uintptr_t)-1)
            ((init_fn)arr[i])(0, NULL, NULL);
}

static henge_image *link_new(const char *path, const char *resolved, const struct mach_header *mh,
                             char *err, size_t errlen)
{
    uint64_t shift, island_size;
    const struct henge_island_hdr *island;
    if (hr_image_layout(mh, &shift, &island, &island_size) != 0) {
        hr_fail(err, errlen, "%s: not a henge image (no __TEXT,__elf section)", path);
        return NULL;
    }
    henge_image *im = calloc(1, sizeof *im);
    if (!im) {
        hr_fail(err, errlen, "out of memory");
        return NULL;
    }
    memcpy(im->path, resolved, PATH_MAX);
    im->base = (uintptr_t)mh + shift;
    im->macho_base = (uintptr_t)mh;
    im->island = island;

    const Elf64_Phdr *tls_ph = NULL;
    struct dynamic_info dyn = {0};
    if (read_segments(im, path, shift, &tls_ph, err, errlen) != 0 ||
        read_dynamic(im, path, &dyn, err, errlen) != 0 ||
        (island && hr_setup_island(mh, island, island_size, path, err, errlen) != 0) ||
        (tls_ph && hr_tls_register(im, tls_ph, err, errlen) != 0) ||
        load_needed(im, path, err, errlen) != 0 ||
        relocate(im, &dyn, err, errlen) != 0) {
        free(im->deps);
        free(im);
        return NULL;
    }
    append_image(im); /* before the initializers, so later images can resolve against it */
    run_initializers(im, &dyn);
    return im;
}

/* Paths being linked right now (DT_NEEDED recursion), to reject cycles. */
#define MAX_DEPTH 64
static const char *g_linking[MAX_DEPTH];
static int g_depth;

henge_image *hr_link_locked(const char *path, char *err, size_t errlen)
{
    char resolved[PATH_MAX];
    const struct mach_header *mh = hr_find_header(path, resolved);
    if (!mh) {
        hr_fail(err, errlen, "%s: image not found in dyld image list (dlopen it first)", path);
        return NULL;
    }
    for (henge_image *im = hr_images; im; im = im->next)
        if (strcmp(im->path, resolved) == 0)
            return im; /* already linked */
    for (int i = 0; i < g_depth; i++)
        if (strcmp(g_linking[i], resolved) == 0) {
            hr_fail(err, errlen, "%s: DT_NEEDED cycle (not supported)", path);
            return NULL;
        }
    if (g_depth == MAX_DEPTH) {
        hr_fail(err, errlen, "%s: DT_NEEDED chain deeper than %d", path, MAX_DEPTH);
        return NULL;
    }
    g_linking[g_depth++] = resolved;
    henge_image *im = link_new(path, resolved, mh, err, errlen);
    g_depth--;
    return im;
}

henge_image *henge_link(const char *path, char *err, size_t errlen)
{
    if (err && errlen)
        err[0] = '\0';
    if (!path) {
        hr_fail(err, errlen, "path is NULL");
        return NULL;
    }
    pthread_mutex_lock(&g_lock);
    henge_image *im = hr_link_locked(path, err, errlen);
    pthread_mutex_unlock(&g_lock);
    return im;
}
