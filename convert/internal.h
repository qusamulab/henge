/* Private interfaces shared by the converter's translation units (not installed).
 * The library is everything in convert/ except main.c (the CLI). */
#ifndef HENGE_CONVERT_INTERNAL_H
#define HENGE_CONVERT_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#include "henge/elf64.h"
#include "henge/henge.h"

#define HC_SHIFT ((uint64_t)HENGE_SHIFT)
#define HC_PAGE ((uint64_t)HENGE_PAGE)
#define HC_MAX_LOADS 16

static inline uint64_t hc_align_down(uint64_t v, uint64_t a) { return v & ~(a - 1); }
static inline uint64_t hc_align_up(uint64_t v, uint64_t a) { return (v + a - 1) & ~(a - 1); }

/* Formats a message into err (if non-NULL) and returns -1. */
int hc_fail(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

/* ---- elf_input.c: parsed and validated input ---- */

struct elf_info {
    const uint8_t *data;
    size_t size;
    const Elf64_Ehdr *eh;
    const Elf64_Phdr *ph;
    Elf64_Phdr loads[HC_MAX_LOADS]; /* PT_LOADs, sorted by vaddr */
    unsigned nloads;
    unsigned first_w;        /* index of the first writable PT_LOAD */
    uint64_t text_end;       /* end of the non-writable memory image */
    uint64_t data_start;     /* page-aligned start of the writable image */
    uint64_t w_file_end;     /* end of writable file-backed bytes (vaddr) */
    uint64_t w_mem_end;      /* end of writable memory (vaddr) */
    const Elf64_Phdr *dyn_ph;
    const Elf64_Dyn *dyn;
    size_t ndyn;
    const char *dynstr;      /* DT_STRTAB, or NULL */
    uint64_t strsz;
    const Elf64_Phdr *tls_ph; /* PT_TLS, or NULL */
};

/* Translate an ELF vaddr range to file bytes via the PT_LOADs. Returns 0 on success. */
int hc_vaddr_to_off(const struct elf_info *e, uint64_t v, uint64_t len, uint64_t *off);

/* Validates the ELF against the M1 input rules (docs/m1-elf-to-macho.md §3) and fills e. */
int hc_elf_parse(struct elf_info *e, const uint8_t *elf, size_t elf_size, char *err, size_t errlen);

/* LC_UUID value: the GNU build-id if present, else a stable hash of the input bytes. */
void hc_elf_uuid(const struct elf_info *e, uint8_t uuid[16]);

/* ---- scan.c: instruction scan over executable code ---- */

enum { HC_PATCH_SVC = 1, HC_PATCH_TPIDR = 2 };

struct hc_patch {
    uint64_t vaddr; /* ELF vaddr of the instruction */
    uint8_t kind;   /* HC_PATCH_* */
    uint8_t reg;    /* HC_PATCH_TPIDR: destination register */
};

struct scan_result {
    unsigned svc_count;   /* svc #0 */
    unsigned tpidr_count; /* mrs xN, tpidr_el0 */
    unsigned x18_count;   /* instructions naming x18 */
    uint64_t first_x18;   /* vaddr of the first one */
    int scs;              /* Shadow Call Stack push/pop seen */
    struct hc_patch *patches; /* in address order; malloc'd */
    size_t npatches;
};

/* Fails on code henge cannot patch (msr tpidr_el0, mrs x30, tpidr_el0). */
int hc_scan_code(const struct elf_info *e, struct scan_result *out, char *err, size_t errlen);
void hc_scan_free(struct scan_result *s);

/* ---- dynsym.c: dynamic symbol table ---- */

/* Undefined (defined = 0) or exported (defined = 1) global/weak dynamic symbols. *out is
 * malloc'd (names too). Returns 0, or -1 when out of memory or the tables are malformed. */
int hc_elf_symbols(const struct elf_info *e, int defined, struct henge_symbol **out, size_t *n, char *err,
                   size_t errlen);
void hc_symbols_free(struct henge_symbol *imports, size_t n);

/* ---- island.c: thunks for the patched instructions, and stubs for missing functions ---- */

#define HC_TP_REGS 31 /* x0-x30 */

struct hc_island {
    uint64_t addr, size; /* Mach-O vmaddr (== file offset) and size */
    uint64_t svc_thunk;  /* these are vmaddrs too; 0 = not needed */
    uint64_t tp_thunk[HC_TP_REGS];
    uint64_t tramps;
    uint64_t stub_table, stub_code, stub_names;
    uint32_t nstubs;
    uint64_t slots; /* the slot words, in __DATA; set by the caller */
};

int hc_island_needed(const struct scan_result *scan, const struct henge_symbol *imports, size_t nimports);
/* Lays the island out from vmaddr `start` and returns its end. */
uint64_t hc_island_plan(const struct scan_result *scan, const struct henge_symbol *imports, size_t nimports,
                        uint64_t start, struct hc_island *is);
/* Writes the island into the Mach-O and patches the code of the ELF image at vmaddr `shift`. */
int hc_island_emit(uint8_t *mo, uint64_t shift, const struct scan_result *scan, const struct hc_island *is,
                   const struct henge_symbol *imports, size_t nimports, char *err, size_t errlen);

/* ---- macho_writer.c ---- */

/* Builds the Mach-O dylib (docs/m1-elf-to-macho.md §4), applying the scan's patches
 * (docs/m2-patching.md). *out comes from hc_buffer_alloc; *shift is where the ELF image starts. */
int hc_macho_write(const struct elf_info *e, const struct henge_convert_opts *opts,
                   const struct scan_result *scan, const struct henge_symbol *imports, size_t nimports,
                   int fd, uint8_t **out, size_t *out_size, uint64_t *shift, char *err, size_t errlen);

/* ---- file.c ---- */

/* An output buffer: zeroed memory, or with fd >= 0 a shared mapping of that file, resized. */
void *hc_buffer_alloc(size_t size, int fd);
void hc_buffer_free(void *buffer, size_t size, int fd);
int hc_map_input(const char *path, const uint8_t **data, size_t *size, char *err, size_t errlen);
/* The output is a temporary file, renamed to path or removed by finish. */
int hc_output_open(const char *path, char **temporary, char *err, size_t errlen);
int hc_output_finish(int fd, const char *temporary, const char *path, int success, char *err, size_t errlen);

/* ---- manifest.c ---- */

/* Returns the malloc'd manifest JSON, or NULL when out of memory. */
char *hc_manifest_build(const struct elf_info *e, const struct henge_convert_opts *opts,
                        const struct scan_result *scan, const struct henge_symbol *imports,
                        size_t nimports, uint64_t shift);

/* ---- sign.c, and cms.c / apple_certs.c for signing with an identity ---- */

extern const uint8_t hc_apple_wwdr_g3[];
extern const size_t hc_apple_wwdr_g3_len;
extern const uint8_t hc_apple_root[];
extern const size_t hc_apple_root_len;

/* Ad hoc when signer is NULL. *out comes from hc_buffer_alloc. */
int hc_sign_to_fd(const uint8_t *macho, size_t size, const char *identifier,
                  const struct henge_signer *signer, int fd, uint8_t **out, size_t *out_size,
                  char *err, size_t errlen);

/* What henge needs from the signer's certificate. */
struct hc_cert_info {
    char team_id[16]; /* subject OU */
};

/* Reads the subject OU out of an X.509 certificate (DER). */
int hc_cert_info_parse(const uint8_t *cert, size_t len, struct hc_cert_info *out, char *err, size_t errlen);

/* Builds the CMS SignedData (DER) for a CodeDirectory: Apple's signed attributes plus the signature
 * from signer->sign. With dummy_sig the signature is zeros and the callback is not called (used to
 * learn the size before the load command that records it is written). *out is malloc'd. */
int hc_cms_build(const struct henge_signer *signer, const uint8_t *cd, size_t cd_len, int dummy_sig,
                 uint8_t **out, size_t *out_len, char *err, size_t errlen);

#endif
