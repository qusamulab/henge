/* Locate the converted image in dyld and connect its Mach-O patch island to the runtime. */
#include "image.h"
#include "../shim.h"

#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const struct mach_header *hr_find_header(const char *path, char *resolved_out)
{
    char want[PATH_MAX], have[PATH_MAX];
    if (!realpath(path, want))
        return NULL;
    uint32_t n = _dyld_image_count();
    for (uint32_t i = 0; i < n; i++) {
        const char *name = _dyld_get_image_name(i);
        if (!name)
            continue;
        if (strcmp(name, want) == 0 || (realpath(name, have) && strcmp(have, want) == 0)) {
            const struct mach_header *mh = _dyld_get_image_header(i);
            if (mh) {
                memcpy(resolved_out, want, PATH_MAX);
                return mh;
            }
        }
    }
    return NULL;
}

static void missing_function(const char *name)
{
    hr_crash_missing(name);
    fprintf(stderr, "henge: unsupported native function: %s\n", name);
    void (*log)(int, const char *, const char *) = henge_shim_lookup("__android_log_write");
    if (log) log(7, "henge: unsupported native function", name);
    abort();
}

/* Reads the converter's layout from the Mach-O load commands: H is the __TEXT,__elf address,
 * the island (if any) is __TEXT,__henge. */
int hr_image_layout(const struct mach_header *mh, uint64_t *shift,
                    const struct henge_island_hdr **island, uint64_t *island_size)
{
    const struct mach_header_64 *h = (const struct mach_header_64 *)mh;
    if (h->magic != MH_MAGIC_64)
        return -1;
    *shift = 0;
    *island = NULL;
    *island_size = 0;
    const uint8_t *lc = (const uint8_t *)(h + 1);
    for (uint32_t i = 0; i < h->ncmds; i++) {
        const struct load_command *c = (const struct load_command *)lc;
        if (c->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *seg = (const struct segment_command_64 *)c;
            const struct section_64 *sect = (const struct section_64 *)(seg + 1);
            for (uint32_t k = 0; k < seg->nsects; k++) {
                if (strcmp(sect[k].segname, "__TEXT") != 0)
                    continue;
                if (strncmp(sect[k].sectname, "__elf", 16) == 0)
                    *shift = sect[k].addr;
                else if (strncmp(sect[k].sectname, "__henge", 16) == 0) {
                    if (sect[k].addr < seg->vmaddr || sect[k].addr - seg->vmaddr > seg->filesize ||
                        sect[k].size > seg->filesize - (sect[k].addr - seg->vmaddr)) return -1;
                    *island = (const struct henge_island_hdr *)((uintptr_t)mh + sect[k].addr);
                    *island_size = sect[k].size;
                }
            }
        }
        lc += c->cmdsize;
    }
    return *shift ? 0 : -1;
}

/* Fills the island's slots so patched svc / tpidr_el0 sites reach the runtime. */
int hr_setup_island(const struct mach_header *mh, const struct henge_island_hdr *is, uint64_t size,
                    const char *path, char *err, size_t errlen)
{
    if (size < sizeof *is || is->magic != HENGE_ISLAND_MAGIC || is->version != HENGE_ISLAND_VERSION)
        return hr_fail(err, errlen, "%s: unknown patch island version (reconvert it)", path);
    if (is->stubs_offset < sizeof *is || is->stubs_offset > size ||
        is->nstubs > (size - is->stubs_offset) / sizeof(struct henge_function_stub))
        return hr_fail(err, errlen, "%s: invalid function-stub table", path);
    uint64_t start = (uintptr_t)is - (uintptr_t)mh;
    const struct henge_function_stub *stubs = (const void *)((const uint8_t *)is + is->stubs_offset);
    for (uint32_t i = 0; i < is->nstubs; i++) {
        uint64_t name = stubs[i].name_vmaddr, entry = stubs[i].entry_vmaddr;
        if (name < start || name - start >= size || entry < start || entry - start > size ||
            size - (entry - start) < 20 || (entry & 3) ||
            !memchr((const char *)mh + name, 0, size - (name - start)))
            return hr_fail(err, errlen, "%s: invalid function-stub entry", path);
    }
    int writable = 0;
    const struct mach_header_64 *header = (const void *)mh;
    const uint8_t *p = (const void *)(header + 1);
    for (uint32_t i = 0; i < header->ncmds; i++) {
        const struct load_command *lc = (const void *)p;
        if (lc->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *seg = (const void *)p;
            uint64_t slot = is->slots_vmaddr;
            if ((seg->initprot & 2) && slot >= seg->vmaddr && slot - seg->vmaddr <= seg->vmsize &&
                8 * HENGE_NSLOTS <= seg->vmsize - (slot - seg->vmaddr) && !(slot & 7)) writable = 1;
        }
        p += lc->cmdsize;
    }
    if (!writable) return hr_fail(err, errlen, "%s: invalid patch-island slots", path);
    if (is->tpidr_sites && hr_thread_init(err, errlen) != 0)
        return -1;
    uintptr_t *slots = (uintptr_t *)((uintptr_t)mh + is->slots_vmaddr);
    slots[HENGE_SLOT_SVC] = (uintptr_t)hr_svc_entry;
    slots[HENGE_SLOT_TP_KEY] = hr_tp_key_offset();
    slots[HENGE_SLOT_TP_SLOW] = (uintptr_t)hr_tp_slow_entry;
    slots[HENGE_SLOT_MISSING] = (uintptr_t)missing_function;
    return 0;
}
