/* Ad-hoc code signing for thin arm64 Mach-O files (what `codesign -s -` does).
 *
 * Layout written at the end of __LINKEDIT (16-byte aligned), all fields big-endian:
 *   SuperBlob (0xfade0cc0)
 *     CodeDirectory (0xfade0c02, v0x20400, CS_ADHOC, SHA-256, 4 KiB pages)
 *     Requirements  (0xfade0c01, empty)   -> special slot -2
 *     CMS wrapper   (0xfade0b01, empty)   ad-hoc: no signature
 *
 * With an identity (henge_sign_identity) the CodeDirectory carries the team ID and the CMS slot a
 * signature made by the caller's key (cms.c).
 */
#include <stdlib.h>
#include <string.h>

#include <CommonCrypto/CommonDigest.h>
#include <mach-o/loader.h>

#include "internal.h"

#define CSMAGIC_EMBEDDED_SIGNATURE 0xfade0cc0u
#define CSMAGIC_CODEDIRECTORY 0xfade0c02u
#define CSMAGIC_REQUIREMENTS 0xfade0c01u
#define CSMAGIC_BLOBWRAPPER 0xfade0b01u
#define CSSLOT_CODEDIRECTORY 0u
#define CSSLOT_REQUIREMENTS 2u
#define CSSLOT_SIGNATURESLOT 0x10000u
#define CS_ADHOC 0x2u
#define CS_HASHTYPE_SHA256 2u
#define CS_EXECSEG_MAIN_BINARY 0x1u
#define CD_VERSION 0x20400u
#define CD_HEADER_SIZE 88u /* CodeDirectory fields up to and including execSegFlags */
#define CS_PAGE_LOG2 12u
#define CS_PAGE (1u << CS_PAGE_LOG2)
#define HASH_SIZE CC_SHA256_DIGEST_LENGTH
#define N_SPECIAL 2u /* slot -1 (Info.plist, unused) and -2 (requirements) */

static void be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static void be64(uint8_t *p, uint64_t v) {
    be32(p, (uint32_t)(v >> 32));
    be32(p + 4, (uint32_t)v);
}

/* ---- the input: what signing needs from its load commands ---- */

struct macho {
    const struct mach_header_64 *header;
    const struct segment_command_64 *text, *linkedit;
    const struct linkedit_data_command *signature; /* the existing LC_CODE_SIGNATURE, or NULL */
    size_t linkedit_off, signature_off;            /* file offsets of those two commands */
    uint64_t first_content; /* lowest file offset of section/segment content after the header */
};

static int check_header(const uint8_t *data, size_t size, char *err, size_t errlen) {
    if (size < sizeof(struct mach_header_64)) return hc_fail(err, errlen, "file too small for a Mach-O header");
    const struct mach_header_64 *mh = (const struct mach_header_64 *)data;
    if (mh->magic != MH_MAGIC_64 || mh->cputype != CPU_TYPE_ARM64)
        return hc_fail(err, errlen, "not a thin arm64 Mach-O");
    if (mh->filetype != MH_DYLIB && mh->filetype != MH_EXECUTE && mh->filetype != MH_BUNDLE)
        return hc_fail(err, errlen, "unsupported Mach-O filetype %u", mh->filetype);
    if (mh->sizeofcmds > size - sizeof *mh) return hc_fail(err, errlen, "load commands extend past end of file");
    return 0;
}

static int read_segment(struct macho *m, const struct segment_command_64 *s, size_t off, char *err, size_t errlen) {
    if (sizeof *s + (uint64_t)s->nsects * sizeof(struct section_64) > s->cmdsize)
        return hc_fail(err, errlen, "bad section count in %.16s", s->segname);
    if (!strncmp(s->segname, SEG_TEXT, 16)) m->text = s;
    if (!strncmp(s->segname, SEG_LINKEDIT, 16)) { m->linkedit = s; m->linkedit_off = off; }
    if (s->fileoff > 0 && s->filesize > 0 && s->fileoff < m->first_content) m->first_content = s->fileoff;
    const struct section_64 *sect = (const struct section_64 *)(s + 1);
    for (uint32_t k = 0; k < s->nsects; k++) {
        uint32_t type = sect[k].flags & SECTION_TYPE;
        if (type == S_ZEROFILL || type == S_GB_ZEROFILL || type == S_THREAD_LOCAL_ZEROFILL) continue;
        if (sect[k].offset > 0 && sect[k].size > 0 && sect[k].offset < m->first_content)
            m->first_content = sect[k].offset;
    }
    return 0;
}

static int parse_macho(struct macho *m, const uint8_t *data, size_t size, char *err, size_t errlen) {
    if (check_header(data, size, err, errlen) != 0) return -1;
    const struct mach_header_64 *mh = (const struct mach_header_64 *)data;
    *m = (struct macho){.header = mh, .first_content = size};
    size_t o = sizeof *mh, end = sizeof *mh + mh->sizeofcmds;
    for (uint32_t i = 0; i < mh->ncmds; i++) {
        if (o + sizeof(struct load_command) > end) return hc_fail(err, errlen, "truncated load command #%u", i);
        const struct load_command *lc = (const struct load_command *)(data + o);
        if (lc->cmdsize < sizeof *lc || o + lc->cmdsize > end)
            return hc_fail(err, errlen, "bad cmdsize in load command #%u", i);
        if (lc->cmd == LC_SEGMENT_64) {
            if (read_segment(m, (const struct segment_command_64 *)lc, o, err, errlen) != 0) return -1;
        } else if (lc->cmd == LC_CODE_SIGNATURE) {
            m->signature = (const struct linkedit_data_command *)lc;
            m->signature_off = o;
        }
        o += lc->cmdsize;
    }
    if (!m->text || !m->linkedit) return hc_fail(err, errlen, "missing __TEXT or __LINKEDIT segment");
    if (m->linkedit->fileoff > size || m->linkedit->filesize > size - m->linkedit->fileoff)
        return hc_fail(err, errlen, "__LINKEDIT extends past end of file");
    if (!m->signature && end + sizeof(struct linkedit_data_command) > m->first_content)
        return hc_fail(err, errlen, "no room for LC_CODE_SIGNATURE after the load commands");
    return 0;
}

/* Bytes covered by the signature end where the old signature started, or at the end of __LINKEDIT
 * when there is none. */
static int unsigned_size(const struct macho *m, uint64_t *size, char *err, size_t errlen) {
    *size = m->linkedit->fileoff + m->linkedit->filesize;
    if (!m->signature) return 0;
    if (m->signature->dataoff < m->linkedit->fileoff || m->signature->dataoff > *size)
        return hc_fail(err, errlen, "existing code signature is not inside __LINKEDIT");
    *size = m->signature->dataoff;
    return 0;
}

/* ---- the signature ---- */

#define SUPERBLOB_SIZE (12u + 3 * 8) /* header and three index entries */
#define REQUIREMENTS_SIZE 12u
#define BLOB_HEADER_SIZE 8u

struct signature {
    const char *identifier;
    const struct henge_signer *signer; /* NULL = ad hoc */
    struct hc_cert_info cert;
    size_t identifier_size, team_size; /* with their NULs; team_size 0 = no team */
    size_t cms_der_size;
    uint64_t code_limit; /* file offset where the signature starts */
    uint32_t ncode;      /* hashed pages */
    uint32_t hash_offset, cd_size, cms_size; /* hash_offset is within the CodeDirectory */
    uint32_t cd_at, requirements_at, cms_at, size; /* within the SuperBlob */
};

static int plan_signature(struct signature *s, const char *identifier, const struct henge_signer *signer,
                          uint64_t content_size, char *err, size_t errlen) {
    *s = (struct signature){.identifier = identifier, .signer = signer, .identifier_size = strlen(identifier) + 1};
    s->code_limit = hc_align_up(content_size, 16);
    if (s->code_limit > UINT32_MAX) return hc_fail(err, errlen, "file too large to sign");
    s->ncode = (uint32_t)((s->code_limit + CS_PAGE - 1) / CS_PAGE);
    if (signer) {
        /* The CMS blob's size goes into the load command, which the CodeDirectory hashes, so learn it
         * with a dummy signature first. */
        uint8_t *dummy;
        if (hc_cert_info_parse(signer->cert, signer->cert_len, &s->cert, err, errlen) != 0) return -1;
        s->team_size = strlen(s->cert.team_id) + 1;
        if (hc_cms_build(signer, (const uint8_t *)identifier, s->identifier_size, 1, &dummy, &s->cms_der_size, err, errlen) != 0)
            return -1;
        free(dummy);
    }
    s->hash_offset = (uint32_t)(CD_HEADER_SIZE + s->identifier_size + s->team_size + N_SPECIAL * HASH_SIZE);
    s->cd_size = s->hash_offset + s->ncode * HASH_SIZE;
    s->cms_size = BLOB_HEADER_SIZE + (uint32_t)s->cms_der_size;
    s->cd_at = SUPERBLOB_SIZE;
    s->requirements_at = s->cd_at + s->cd_size;
    s->cms_at = s->requirements_at + REQUIREMENTS_SIZE;
    s->size = s->cms_at + s->cms_size;
    return 0;
}

/* Points LC_CODE_SIGNATURE (added if there is none) and __LINKEDIT at the new signature. */
static void update_load_commands(uint8_t *mo, const struct macho *in, uint64_t dataoff, uint32_t datasize) {
    struct mach_header_64 *mh = (struct mach_header_64 *)mo;
    struct linkedit_data_command *cs;
    if (in->signature) {
        cs = (struct linkedit_data_command *)(mo + in->signature_off);
    } else {
        cs = (struct linkedit_data_command *)(mo + sizeof *mh + mh->sizeofcmds);
        cs->cmd = LC_CODE_SIGNATURE;
        cs->cmdsize = sizeof *cs;
        mh->ncmds++;
        mh->sizeofcmds += sizeof *cs;
    }
    cs->dataoff = (uint32_t)dataoff;
    cs->datasize = datasize;
    struct segment_command_64 *linkedit = (struct segment_command_64 *)(mo + in->linkedit_off);
    linkedit->filesize = dataoff + datasize - linkedit->fileoff;
    uint64_t vmsize = hc_align_up(linkedit->filesize, HC_PAGE);
    if (linkedit->vmsize < vmsize) linkedit->vmsize = vmsize;
}

/* The SuperBlob's index and the headers of the blobs around the CodeDirectory. */
static void write_superblob(uint8_t *sb, const struct signature *s) {
    be32(sb, CSMAGIC_EMBEDDED_SIGNATURE);
    be32(sb + 4, s->size);
    be32(sb + 8, 3);
    be32(sb + 12, CSSLOT_CODEDIRECTORY); be32(sb + 16, s->cd_at);
    be32(sb + 20, CSSLOT_REQUIREMENTS);  be32(sb + 24, s->requirements_at);
    be32(sb + 28, CSSLOT_SIGNATURESLOT); be32(sb + 32, s->cms_at);

    uint8_t *requirements = sb + s->requirements_at;
    be32(requirements, CSMAGIC_REQUIREMENTS);
    be32(requirements + 4, REQUIREMENTS_SIZE);
    be32(requirements + 8, 0);

    uint8_t *cms = sb + s->cms_at;
    be32(cms, CSMAGIC_BLOBWRAPPER);
    be32(cms + 4, s->cms_size);
}

/* Everything the CodeDirectory hashes must be final. */
static void write_code_directory(uint8_t *mo, const struct signature *s, const struct macho *in) {
    uint8_t *sb = mo + s->code_limit, *cd = sb + s->cd_at;
    be32(cd + 0, CSMAGIC_CODEDIRECTORY);
    be32(cd + 4, s->cd_size);
    be32(cd + 8, CD_VERSION);
    be32(cd + 12, s->signer ? 0 : CS_ADHOC);
    be32(cd + 16, s->hash_offset);
    be32(cd + 20, CD_HEADER_SIZE); /* identOffset */
    be32(cd + 24, N_SPECIAL);
    be32(cd + 28, s->ncode);
    be32(cd + 32, (uint32_t)s->code_limit);
    cd[36] = HASH_SIZE;
    cd[37] = CS_HASHTYPE_SHA256;
    cd[38] = 0; /* platform */
    cd[39] = CS_PAGE_LOG2;
    /* spare2, scatterOffset, teamOffset, spare3, codeLimit64: 0 */
    be64(cd + 64, in->text->fileoff);  /* execSegBase */
    be64(cd + 72, in->text->filesize); /* execSegLimit */
    be64(cd + 80, in->header->filetype == MH_EXECUTE ? CS_EXECSEG_MAIN_BINARY : 0);
    memcpy(cd + CD_HEADER_SIZE, s->identifier, s->identifier_size);
    if (s->team_size) {
        size_t team_offset = CD_HEADER_SIZE + s->identifier_size;
        be32(cd + 48, (uint32_t)team_offset);
        memcpy(cd + team_offset, s->cert.team_id, s->team_size);
    }

    /* Special slot -2 = hash of the requirements blob; slot -1 stays zero. */
    uint8_t *hashes = cd + s->hash_offset;
    CC_SHA256(sb + s->requirements_at, REQUIREMENTS_SIZE, hashes - CSSLOT_REQUIREMENTS * HASH_SIZE);
    for (uint32_t i = 0; i < s->ncode; i++) {
        uint64_t start = (uint64_t)i * CS_PAGE;
        uint64_t n = s->code_limit - start < CS_PAGE ? s->code_limit - start : CS_PAGE;
        CC_SHA256(mo + start, (CC_LONG)n, hashes + i * HASH_SIZE);
    }
}

/* Signs the finished CodeDirectory. */
static int write_cms(uint8_t *sb, const struct signature *s, char *err, size_t errlen) {
    uint8_t *der;
    size_t size;
    if (hc_cms_build(s->signer, sb + s->cd_at, s->cd_size, 0, &der, &size, err, errlen) != 0) return -1;
    int fits = size == s->cms_der_size;
    if (fits) memcpy(sb + s->cms_at + BLOB_HEADER_SIZE, der, size);
    free(der);
    return fits ? 0 : hc_fail(err, errlen, "internal error: CMS size changed (%zu -> %zu)", s->cms_der_size, size);
}

int hc_sign_to_fd(const uint8_t *macho, size_t size, const char *identifier, const struct henge_signer *signer,
                  int fd, uint8_t **out, size_t *out_size, char *err, size_t errlen) {
    *out = NULL;
    *out_size = 0;
    if (!identifier || !*identifier) return hc_fail(err, errlen, "signing identifier is required");
    struct macho in;
    struct signature sig;
    uint64_t content_size;
    if (parse_macho(&in, macho, size, err, errlen) != 0 || unsigned_size(&in, &content_size, err, errlen) != 0 ||
        plan_signature(&sig, identifier, signer, content_size, err, errlen) != 0)
        return -1;

    uint32_t datasize = (uint32_t)hc_align_up(sig.size, 16);
    size_t total = (size_t)(sig.code_limit + datasize);
    uint8_t *mo = hc_buffer_alloc(total, fd);
    if (!mo) return hc_fail(err, errlen, "out of memory");
    memcpy(mo, macho, (size_t)content_size);
    update_load_commands(mo, &in, sig.code_limit, datasize); /* before hashing: page 0 covers the header */
    write_superblob(mo + sig.code_limit, &sig);
    write_code_directory(mo, &sig, &in);
    if (signer && write_cms(mo + sig.code_limit, &sig, err, errlen) != 0) {
        hc_buffer_free(mo, total, fd);
        return -1;
    }
    *out = mo;
    *out_size = total;
    return 0;
}

int henge_sign_adhoc(const uint8_t *macho, size_t size, const char *identifier, uint8_t **out,
                     size_t *out_size, char *err, size_t errlen) {
    return hc_sign_to_fd(macho, size, identifier, NULL, -1, out, out_size, err, errlen);
}

int henge_sign_identity(const uint8_t *macho, size_t size, const char *identifier,
                        const struct henge_signer *signer, uint8_t **out, size_t *out_size, char *err,
                        size_t errlen) {
    *out = NULL;
    *out_size = 0;
    if (!signer || !signer->cert || !signer->sign || signer->signature_len == 0)
        return hc_fail(err, errlen, "incomplete signer");
    return hc_sign_to_fd(macho, size, identifier, signer, -1, out, out_size, err, errlen);
}
