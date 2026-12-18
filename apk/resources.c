/* Best-effort lookup of the default application label in resources.arsc.
 * Unsupported configurations and malformed resources leave the filename fallback intact. */
#include "internal.h"

#include <stdlib.h>

#define RES_TABLE 0x0002
#define RES_TABLE_PACKAGE 0x0200
#define RES_TABLE_TYPE 0x0201
#define FLAG_SPARSE 0x01
#define FLAG_OFFSET16 0x02
#define ENTRY_COMPLEX 0x01
#define ENTRY_COMPACT 0x08

struct chunk {
    const uint8_t *data;
    uint16_t type, header;
    uint32_t size;
};

static int read_chunk(struct chunk *c, const uint8_t *data, size_t available) {
    if (available < 8) return -1;
    c->data = data;
    c->type = ha_u16(data);
    c->header = ha_u16(data + 2);
    c->size = ha_u32(data + 4);
    return c->header >= 8 && c->header <= c->size && c->size <= available ? 0 : -1;
}

/* Type offsets are either byte offsets, 16-bit word offsets, or sparse index/offset pairs. */
static uint32_t entry_offset(const struct chunk *type, uint16_t index, uint32_t start) {
    const uint8_t *offsets = type->data + type->header;
    uint32_t count = ha_u32(type->data + 12);
    uint32_t bytes = start - type->header;
    uint8_t flags = type->data[9];
    if (flags & FLAG_SPARSE) {
        if (count > bytes / 4) return UINT32_MAX;
        for (uint32_t i = 0; i < count; i++)
            if (ha_u16(offsets + i * 4) == index)
                return 4u * ha_u16(offsets + i * 4 + 2);
        return UINT32_MAX;
    }
    if (index >= count) return UINT32_MAX;
    if (flags & FLAG_OFFSET16) {
        if (count > bytes / 2) return UINT32_MAX;
        uint16_t off = ha_u16(offsets + index * 2);
        return off == UINT16_MAX ? UINT32_MAX : 4u * off;
    }
    if (count > bytes / 4) return UINT32_MAX;
    return ha_u32(offsets + index * 4);
}

static int find_value(const struct chunk *package, uint32_t id, uint8_t *kind, uint32_t *value) {
    uint32_t type_offset = package->header >= 288 ? ha_u32(package->data + 284) : 0;
    for (size_t pos = package->header; pos < package->size;) {
        struct chunk type;
        if (read_chunk(&type, package->data + pos, package->size - pos)) return -1;
        pos += type.size;
        if (type.type != RES_TABLE_TYPE || type.header < 24 ||
            type.data[8] + type_offset != ((id >> 16) & 0xff)) continue;
        /* The default ResTable_config has only its size set. */
        uint32_t config = ha_u32(type.data + 20);
        if (config < 4 || config > (uint32_t)type.header - 20) continue;
        uint32_t i = 4;
        while (i < config && !type.data[20 + i]) i++;
        if (i != config) continue;

        uint32_t start = ha_u32(type.data + 16);
        if (start < type.header || start > type.size) return -1;
        uint32_t off = entry_offset(&type, (uint16_t)id, start);
        if (off == UINT32_MAX) continue;
        if (off > type.size - start || type.size - start - off < 8) return -1;
        const uint8_t *entry = type.data + start + off;
        uint16_t flags = ha_u16(entry + 2);
        if (flags & ENTRY_COMPLEX) return -1;
        if (flags & ENTRY_COMPACT) {
            *kind = entry[3];
            *value = ha_u32(entry + 4);
        } else {
            uint16_t len = ha_u16(entry);
            if (len < 8 || len > type.size - start - off - 8) return -1;
            *kind = entry[len + 3];
            *value = ha_u32(entry + len + 4);
        }
        return 0;
    }
    return -1;
}

static void lookup(const uint8_t *data, size_t size, uint32_t id, char *out, size_t cap) {
    struct chunk table;
    if (read_chunk(&table, data, size) || table.type != RES_TABLE || table.header < 12) return;
    struct ha_pool pool = {0};
    for (size_t pos = table.header; pos < table.size;) {
        struct chunk c;
        if (read_chunk(&c, data + pos, table.size - pos)) return;
        pos += c.size;
        if (c.type == RES_STRING_POOL && !pool.chunk) {
            if (ha_parse_pool(&pool, c.data, c.size, c.header)) return;
        } else if (c.type == RES_TABLE_PACKAGE && c.header >= 284 && ha_u32(c.data + 8) == id >> 24) {
            /* Follow local aliases only, bounding cycles and long chains. */
            for (int depth = 0; depth < 8; depth++) {
                uint8_t kind;
                uint32_t value;
                if (find_value(&c, id, &kind, &value)) return;
                if (kind == TYPE_STRING) ha_pool_get(&pool, value, out, cap);
                if (kind != TYPE_REFERENCE || value >> 24 != id >> 24) return;
                id = value;
            }
            return;
        }
    }
}

void ha_resource_string(const henge_apk *apk, uint32_t id, char *out, size_t cap) {
    if (!cap) return;
    out[0] = 0;
    long index = henge_apk_find(apk, "resources.arsc");
    /* An optional display label must not require an unbounded allocation during indexing. */
    if (index < 0 || apk->entries[index].usize > (32u << 20)) return;
    uint8_t *data;
    size_t size;
    if (henge_apk_extract(apk, (size_t)index, &data, &size, NULL, 0)) return;
    lookup(data, size, id, out, cap);
    free(data);
}
