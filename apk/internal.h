/* Private interfaces shared by the APK reader's translation units (not installed).
 *
 *   apk.c         archive lifetime, enumeration and indexed name lookup
 *   zip.c         ZIP central directory, entry extraction (stored / deflate)
 *   axml.c        binary XML (AndroidManifest.xml) parsing
 *   resources.c   default application label from resources.arsc
 *   string_pool.c shared XML and resource table strings
 */
#ifndef HENGE_APK_INTERNAL_H
#define HENGE_APK_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#include "henge/apk.h"

struct apk_entry {
    char *name;
    uint16_t flags, method;
    uint32_t crc;
    uint64_t csize, usize, lho; /* compressed size, uncompressed size, local header offset */
};

struct henge_apk {
    const uint8_t *data;
    size_t size;
    int mapped; /* data is our mmap */
    struct apk_entry *entries;
    struct apk_entry **by_name; /* sorted pointers; entries stay in archive order */
    size_t count;
};

#define RES_STRING_POOL 0x0001
#define TYPE_REFERENCE 0x01
#define TYPE_STRING 0x03

struct ha_pool {
    const uint8_t *chunk;
    size_t size;           /* chunk size */
    const uint8_t *offsets; /* u32[count] */
    uint32_t count;
    uint32_t strings_start;
    int utf8;
};

int ha_parse_pool(struct ha_pool *p, const uint8_t *c, size_t size, size_t hsize);
int ha_pool_get(const struct ha_pool *p, uint32_t idx, char *out, size_t cap);
void ha_resource_string(const henge_apk *apk, uint32_t id, char *out, size_t cap);

/* Formats a message into err (if non-NULL) and returns -1. */
int ha_fail(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
int ha_read_central_directory(henge_apk *apk, char *err, size_t errlen);

static inline uint16_t ha_u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline uint32_t ha_u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline uint64_t ha_u64(const uint8_t *p) { return ha_u32(p) | (uint64_t)ha_u32(p + 4) << 32; }

#endif
