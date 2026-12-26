/* DEX file access. Input is untrusted-ish (the app's own APK) but still bounds-checked at the
 * table level; the interpreter trusts verified-looking bytecode. */
#include "../vm.h"
#include "dex_read.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t dex_uleb(const uint8_t **pp)
{
    const uint8_t *p = *pp;
    uint32_t r = 0;
    int shift = 0;
    for (;;) {
        uint8_t b = *p++;
        r |= (uint32_t)(b & 0x7f) << shift;
        if (!(b & 0x80))
            break;
        shift += 7;
    }
    *pp = p;
    return r;
}

int32_t dex_sleb(const uint8_t **pp)
{
    const uint8_t *p = *pp;
    int32_t r = 0;
    int shift = 0;
    uint8_t b;
    do {
        b = *p++;
        r |= (int32_t)(b & 0x7f) << shift;
        shift += 7;
    } while (b & 0x80);
    if (shift < 32 && (b & 0x40))
        r |= -(1 << shift);
    *pp = p;
    return r;
}

/* header_item */
#define HEADER_SIZE 0x70
#define HEADER_STRING_IDS 0x38
#define HEADER_TYPE_IDS 0x40
#define HEADER_PROTO_IDS 0x48
#define HEADER_FIELD_IDS 0x50
#define HEADER_METHOD_IDS 0x58
#define HEADER_CLASS_DEFS 0x60

struct table { const uint8_t *entries; uint32_t count; };

/* Reads the {count, offset} pair at `field` of the header; returns 0 if the table is within the file. */
static int read_table(const Dex *dex, uint32_t field, uint32_t entry_size, struct table *out)
{
    uint32_t offset = rd32(dex->data + field + 4);
    out->count = rd32(dex->data + field);
    out->entries = dex->data + offset;
    return (uint64_t)offset + (uint64_t)out->count * entry_size > dex->size ? -1 : 0;
}

static void *new_cache(uint32_t count, size_t size) { return calloc(count ? count : 1, size); }

int dex_open(Dex *dex, const uint8_t *data, size_t size, char *err, size_t errlen)
{
    memset(dex, 0, sizeof *dex);
    if (size < HEADER_SIZE || memcmp(data, "dex\n", 4) != 0) {
        snprintf(err, errlen, "not a dex file");
        return -1;
    }
    dex->data = data;
    dex->size = size;

    struct table strings, types, protos, fields, methods, classes;
    const char *bad = read_table(dex, HEADER_STRING_IDS, 4, &strings)    ? "string"
                      : read_table(dex, HEADER_TYPE_IDS, 4, &types)      ? "type"
                      : read_table(dex, HEADER_PROTO_IDS, 12, &protos)   ? "proto"
                      : read_table(dex, HEADER_FIELD_IDS, 8, &fields)    ? "field"
                      : read_table(dex, HEADER_METHOD_IDS, 8, &methods)  ? "method"
                      : read_table(dex, HEADER_CLASS_DEFS, 32, &classes) ? "class"
                                                                         : NULL;
    if (bad) {
        snprintf(err, errlen, "bad %s table", bad);
        return -1;
    }
    dex->string_ids = strings.entries;
    dex->nstrings = strings.count;
    dex->type_ids = types.entries;
    dex->ntypes = types.count;
    dex->proto_ids = protos.entries;
    dex->nprotos = protos.count;
    dex->field_ids = fields.entries;
    dex->nfields = fields.count;
    dex->method_ids = methods.entries;
    dex->nmethods = methods.count;
    dex->class_defs = classes.entries;
    dex->nclasses = classes.count;

    dex->strings = new_cache(dex->nstrings, sizeof *dex->strings);
    dex->classes_by_type = new_cache(dex->ntypes, sizeof *dex->classes_by_type);
    dex->res_methods = new_cache(dex->nmethods, sizeof *dex->res_methods);
    dex->msigs = new_cache(dex->nmethods, sizeof *dex->msigs);
    dex->res_fields = new_cache(dex->nfields, sizeof *dex->res_fields);
    dex->res_strings = new_cache(dex->nstrings, sizeof *dex->res_strings);
    if (!dex->strings || !dex->classes_by_type || !dex->res_methods || !dex->msigs || !dex->res_fields || !dex->res_strings) {
        snprintf(err, errlen, "out of memory");
        dex_close(dex);
        return -1;
    }
    return 0;
}

void dex_close(Dex *dex)
{
    if (!dex)
        return;
    free(dex->strings);
    free(dex->classes_by_type);
    free(dex->res_methods);
    free(dex->msigs);
    free(dex->res_fields);
    free(dex->res_strings);
    memset(dex, 0, sizeof *dex);
}

const char *dex_string(Dex *dex, uint32_t idx)
{
    if (idx >= dex->nstrings)
        return "";
    if (!dex->strings[idx]) {
        const uint8_t *p = dex->data + rd32(dex->string_ids + idx * 4);
        dex_uleb(&p); /* UTF-16 length */
        dex->strings[idx] = (const char *)p;
    }
    return dex->strings[idx];
}

const char *dex_type(Dex *dex, uint32_t type_idx)
{
    if (type_idx >= dex->ntypes)
        return "";
    return dex_string(dex, rd32(dex->type_ids + type_idx * 4));
}
