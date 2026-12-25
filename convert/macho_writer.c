/* Mach-O emission: wrap the ELF image in a minimal MH_DYLIB (docs/m1-elf-to-macho.md §4).
 *
 * plan_layout decides every address and size, then the put_* functions append the load commands in
 * file order. The patch island is island.c's. */
#include <string.h>

#include <mach-o/loader.h>
#include <mach-o/nlist.h>

#include "internal.h"

#define PAGE HC_PAGE
#define PAGE_LOG2 14
#define MARKER_SYM "_henge_image_marker"
#define LIBSYSTEM_PATH "/usr/lib/libSystem.B.dylib"
#define CODESIG_ROOM 256 /* left after the load commands for the signer's LC_CODE_SIGNATURE */
#define VERSION(major) ((uint32_t)(major) << 16)

#define TEXT_FLAGS (S_REGULAR | S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS)

/* A segment or section; vmaddr is the image's base 0 plus the file offset, except for __LINKEDIT. */
struct range { uint64_t addr, off, vmsize, filesize; };

struct layout {
    uint64_t shift; /* H: the ELF image's address */
    int patched;    /* has an island */
    struct hc_island island;
    struct range text, data, linkedit;
    uint32_t ncmds, sizeofcmds, strsize;
    size_t total; /* file size */
};

/* The file being written; off is where the next command goes. */
struct writer { uint8_t *out; size_t off; };

static void put(struct writer *w, const void *src, size_t n) {
    memcpy(w->out + w->off, src, n);
    w->off += n;
}

/* A dylib command with its trailing path, padded to 8 bytes. */
static uint32_t dylib_cmd_size(const char *path) {
    return (uint32_t)hc_align_up(sizeof(struct dylib_command) + strlen(path) + 1, 8);
}

static void plan_commands(struct layout *l, const struct henge_convert_opts *opts) {
    l->ncmds = 8; /* 3 segments, id, build, uuid, symtab, dysymtab */
    l->sizeofcmds = (uint32_t)(3 * sizeof(struct segment_command_64) + (2 + l->patched) * sizeof(struct section_64) +
                               dylib_cmd_size(opts->install_name) + sizeof(struct build_version_command) +
                               sizeof(struct uuid_command) + sizeof(struct symtab_command) +
                               sizeof(struct dysymtab_command));
    if (opts->link_libsystem) {
        l->ncmds++;
        l->sizeofcmds += dylib_cmd_size(LIBSYSTEM_PATH);
    }
}

static int plan_layout(struct layout *l, const struct elf_info *e, const struct henge_convert_opts *opts,
                       const struct scan_result *scan, const struct henge_symbol *imports, size_t nimports,
                       char *err, size_t errlen) {
    memset(l, 0, sizeof *l);
    l->patched = hc_island_needed(scan, imports, nimports);
    plan_commands(l, opts);

    /* Header area: commands, then the island, which can make it larger. */
    uint64_t lc_end = sizeof(struct mach_header_64) + l->sizeofcmds + CODESIG_ROOM;
    l->shift = HC_SHIFT;
    if (l->patched) {
        uint64_t end = hc_align_up(hc_island_plan(scan, imports, nimports, hc_align_up(lc_end, 16), &l->island), PAGE);
        if (end > l->shift) l->shift = end;
    } else if (lc_end > l->shift) {
        return hc_fail(err, errlen, "load commands do not fit in the %u-byte header area (install name too long?)",
                       (unsigned)l->shift);
    }

    /* The island's slots go just past the image. */
    uint64_t mem_end = e->w_mem_end;
    if (l->patched) {
        uint64_t slots = hc_align_up(e->w_mem_end, 16);
        l->island.slots = l->shift + slots;
        mem_end = slots + 8 * HENGE_NSLOTS;
    }

    l->text.vmsize = l->text.filesize = l->shift + e->data_start;
    l->data.addr = l->data.off = l->shift + e->data_start;
    l->data.vmsize = hc_align_up(mem_end, PAGE) - e->data_start;
    l->data.filesize = hc_align_up(e->w_file_end, PAGE) - e->data_start;

    l->strsize = (uint32_t)hc_align_up(1 + sizeof(MARKER_SYM), 8); /* leading NUL + name + NUL */
    l->linkedit.addr = l->data.addr + l->data.vmsize;
    l->linkedit.off = l->data.off + l->data.filesize;
    l->linkedit.filesize = sizeof(struct nlist_64) + l->strsize;
    l->linkedit.vmsize = hc_align_up(l->linkedit.filesize, PAGE);
    l->total = (size_t)(l->linkedit.off + l->linkedit.filesize);
    return 0;
}

/* ---- load commands ---- */

static void put_segment(struct writer *w, const char *name, const struct range *r, vm_prot_t prot, uint32_t nsects) {
    struct segment_command_64 seg = {
        .cmd = LC_SEGMENT_64,
        .cmdsize = (uint32_t)(sizeof seg + nsects * sizeof(struct section_64)),
        .vmaddr = r->addr,
        .vmsize = r->vmsize,
        .fileoff = r->off,
        .filesize = r->filesize,
        .maxprot = prot,
        .initprot = prot,
        .nsects = nsects,
    };
    strncpy(seg.segname, name, sizeof seg.segname);
    put(w, &seg, sizeof seg);
}

static void put_section(struct writer *w, const char *segment, const char *name, uint64_t addr, uint64_t size,
                        uint32_t align_log2, uint32_t flags) {
    struct section_64 sect = {.addr = addr, .size = size, .offset = (uint32_t)addr, .align = align_log2, .flags = flags};
    strncpy(sect.segname, segment, sizeof sect.segname);
    strncpy(sect.sectname, name, sizeof sect.sectname);
    put(w, &sect, sizeof sect);
}

static void put_segments(struct writer *w, const struct layout *l, const struct elf_info *e) {
    put_segment(w, SEG_TEXT, &l->text, VM_PROT_READ | VM_PROT_EXECUTE, 1 + (uint32_t)l->patched);
    if (l->patched) put_section(w, SEG_TEXT, "__henge", l->island.addr, l->island.size, 4, TEXT_FLAGS);
    put_section(w, SEG_TEXT, "__elf", l->shift, e->text_end, PAGE_LOG2, TEXT_FLAGS);
    put_segment(w, SEG_DATA, &l->data, VM_PROT_READ | VM_PROT_WRITE, 1);
    put_section(w, SEG_DATA, "__elf_data", l->data.addr, l->data.filesize, PAGE_LOG2, S_REGULAR);
    put_segment(w, SEG_LINKEDIT, &l->linkedit, VM_PROT_READ, 0);
}

static void put_dylib(struct writer *w, uint32_t cmd, const char *path, uint32_t timestamp, uint32_t version) {
    struct dylib_command dc = {
        .cmd = cmd,
        .cmdsize = dylib_cmd_size(path),
        .dylib = {.name.offset = sizeof dc, .timestamp = timestamp,
                  .current_version = version, .compatibility_version = VERSION(1)},
    };
    size_t end = w->off + dc.cmdsize;
    put(w, &dc, sizeof dc);
    put(w, path, strlen(path));
    w->off = end; /* NUL + padding already zero */
}

static void put_build_version(struct writer *w, enum henge_platform platform) {
    uint32_t version = platform == HENGE_PLATFORM_MACOS ? VERSION(13) : VERSION(16);
    struct build_version_command bv = {
        .cmd = LC_BUILD_VERSION, .cmdsize = sizeof bv, .platform = (uint32_t)platform, .minos = version, .sdk = version,
    };
    put(w, &bv, sizeof bv);
}

static void put_uuid(struct writer *w, const struct elf_info *e) {
    struct uuid_command uc = {.cmd = LC_UUID, .cmdsize = sizeof uc};
    hc_elf_uuid(e, uc.uuid);
    put(w, &uc, sizeof uc);
}

/* One external symbol, the marker. */
static void put_symtab(struct writer *w, const struct layout *l) {
    struct symtab_command st = {
        .cmd = LC_SYMTAB,
        .cmdsize = sizeof st,
        .symoff = (uint32_t)l->linkedit.off,
        .nsyms = 1,
        .stroff = (uint32_t)(l->linkedit.off + sizeof(struct nlist_64)),
        .strsize = l->strsize,
    };
    put(w, &st, sizeof st);
    struct dysymtab_command dst = {.cmd = LC_DYSYMTAB, .cmdsize = sizeof dst, .nextdefsym = 1, .iundefsym = 1};
    put(w, &dst, sizeof dst);
}

/* ---- the file ---- */

static void put_linkedit(struct writer *w, const struct layout *l) {
    struct nlist_64 nl = {.n_un.n_strx = 1, .n_type = N_SECT | N_EXT, .n_sect = (uint8_t)(1 + l->patched),
                          .n_value = l->shift};
    w->off = (size_t)l->linkedit.off;
    put(w, &nl, sizeof nl);
    w->off++; /* leading NUL */
    put(w, MARKER_SYM, sizeof(MARKER_SYM));
}

int hc_macho_write(const struct elf_info *e, const struct henge_convert_opts *opts,
                   const struct scan_result *scan, const struct henge_symbol *imports, size_t nimports,
                   int fd, uint8_t **out, size_t *out_size, uint64_t *shift, char *err, size_t errlen) {
    struct layout l;
    if (plan_layout(&l, e, opts, scan, imports, nimports, err, errlen) != 0) return -1;
    uint8_t *mo = hc_buffer_alloc(l.total, fd);
    if (!mo) return hc_fail(err, errlen, "out of memory");

    for (unsigned i = 0; i < e->nloads; i++)
        memcpy(mo + l.shift + e->loads[i].p_vaddr, e->data + e->loads[i].p_offset, e->loads[i].p_filesz);
    if (l.patched && hc_island_emit(mo, l.shift, scan, &l.island, imports, nimports, err, errlen) != 0) {
        hc_buffer_free(mo, l.total, fd);
        return -1;
    }

    struct writer w = {mo, 0};
    struct mach_header_64 mh = {
        .magic = MH_MAGIC_64,
        .cputype = CPU_TYPE_ARM64,
        .cpusubtype = CPU_SUBTYPE_ARM64_ALL,
        .filetype = MH_DYLIB,
        .ncmds = l.ncmds,
        .sizeofcmds = l.sizeofcmds,
        .flags = MH_NOUNDEFS | MH_DYLDLINK | MH_TWOLEVEL | MH_NO_REEXPORTED_DYLIBS,
    };
    put(&w, &mh, sizeof mh);
    put_segments(&w, &l, e);
    put_dylib(&w, LC_ID_DYLIB, opts->install_name, 1, VERSION(1));
    put_build_version(&w, opts->platform);
    put_uuid(&w, e);
    put_symtab(&w, &l);
    if (opts->link_libsystem) put_dylib(&w, LC_LOAD_DYLIB, LIBSYSTEM_PATH, 2, VERSION(1351));
    if (w.off != sizeof mh + l.sizeofcmds) {
        hc_buffer_free(mo, l.total, fd);
        return hc_fail(err, errlen, "internal error: load command size mismatch (%zu vs %zu)", w.off,
                       sizeof mh + (size_t)l.sizeofcmds);
    }
    put_linkedit(&w, &l);

    *out = mo;
    *out_size = l.total;
    *shift = l.shift;
    return 0;
}
