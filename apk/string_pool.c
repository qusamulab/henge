/* Android binary XML and resource tables share the ResStringPool encoding. */
#include "internal.h"
#include <string.h>

#define POOL_UTF8 0x100

/* Appends code point c as UTF-8 to out (capacity cap incl. NUL). */
static void put_utf8(char *out, size_t cap, size_t *n, uint32_t c) {
    uint8_t b[4];
    size_t k;
    if (c < 0x80) { b[0] = (uint8_t)c; k = 1; }
    else if (c < 0x800) { b[0] = (uint8_t)(0xc0 | c >> 6); b[1] = (uint8_t)(0x80 | (c & 0x3f)); k = 2; }
    else if (c < 0x10000) {
        b[0] = (uint8_t)(0xe0 | c >> 12); b[1] = (uint8_t)(0x80 | ((c >> 6) & 0x3f));
        b[2] = (uint8_t)(0x80 | (c & 0x3f)); k = 3;
    } else {
        b[0] = (uint8_t)(0xf0 | c >> 18); b[1] = (uint8_t)(0x80 | ((c >> 12) & 0x3f));
        b[2] = (uint8_t)(0x80 | ((c >> 6) & 0x3f)); b[3] = (uint8_t)(0x80 | (c & 0x3f)); k = 4;
    }
    if (*n + k >= cap) return; /* truncate at a code point boundary */
    memcpy(out + *n, b, k);
    *n += k;
}

/* Copies string idx into out as NUL-terminated UTF-8 (truncated to cap). Returns 0 or -1. */
int ha_pool_get(const struct ha_pool *p, uint32_t idx, char *out, size_t cap) {
    if (cap == 0) return -1;
    out[0] = '\0';
    if (!p->chunk || idx >= p->count) return -1;
    uint64_t off = (uint64_t)p->strings_start + ha_u32(p->offsets + 4 * (size_t)idx);
    if (off >= p->size) return -1;
    const uint8_t *s = p->chunk + off, *end = p->chunk + p->size;
    size_t n = 0;
    if (p->utf8) {
        /* utf16 length (1 or 2 bytes), then utf8 length (1 or 2 bytes), then bytes */
        for (int field = 0; field < 2; field++) {
            if (s >= end) return -1;
            uint32_t len = *s++;
            if (len & 0x80) {
                if (s >= end) return -1;
                len = (len & 0x7f) << 8 | *s++;
            }
            if (field == 1) {
                if ((size_t)(end - s) < len) return -1;
                n = len < cap - 1 ? len : cap - 1;
                memcpy(out, s, n);
            }
        }
    } else {
        if (end - s < 2) return -1;
        uint32_t len = ha_u16(s);
        s += 2;
        if (len & 0x8000) {
            if (end - s < 2) return -1;
            len = (len & 0x7fff) << 16 | ha_u16(s);
            s += 2;
        }
        if ((size_t)(end - s) / 2 < len) return -1;
        for (uint32_t i = 0; i < len; i++) {
            uint32_t c = ha_u16(s + 2 * (size_t)i);
            if (c >= 0xd800 && c < 0xdc00 && i + 1 < len) {
                uint32_t d = ha_u16(s + 2 * (size_t)(i + 1));
                if (d >= 0xdc00 && d < 0xe000) {
                    c = 0x10000 + ((c - 0xd800) << 10) + (d - 0xdc00);
                    i++;
                }
            }
            put_utf8(out, cap, &n, c);
        }
    }
    out[n] = '\0';
    return 0;
}

int ha_parse_pool(struct ha_pool *p, const uint8_t *c, size_t size, size_t hsize) {
    if (hsize < 28 || hsize > size) return -1;
    uint32_t count = ha_u32(c + 8);
    uint32_t flags = ha_u32(c + 16);
    uint32_t strings_start = ha_u32(c + 20);
    if (count > (size - hsize) / 4) return -1;
    p->chunk = c;
    p->size = size;
    p->offsets = c + hsize;
    p->count = count;
    p->strings_start = strings_start;
    p->utf8 = (flags & POOL_UTF8) != 0;
    return 0;
}
