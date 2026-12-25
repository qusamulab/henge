/* Binary XML (AXML) parsing for AndroidManifest.xml. Only the fields in
 * struct henge_apk_manifest are extracted. Every offset is bounds-checked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "internal.h"

/* ResChunk_header types */
#define RES_XML 0x0003
#define RES_XML_START_ELEMENT 0x0102
#define RES_XML_END_ELEMENT 0x0103
#define RES_XML_RESOURCE_MAP 0x0180

/* Res_value data types */
#define TYPE_FIRST_INT 0x10
#define TYPE_INT_BOOLEAN 0x12
#define TYPE_LAST_INT 0x1f

/* android:* attribute resource IDs */
#define ATTR_LABEL 0x01010001u
#define ATTR_NAME 0x01010003u
#define ATTR_HAS_CODE 0x0101000cu
#define ATTR_MIN_SDK 0x0101020cu
#define ATTR_VERSION_CODE 0x0101021bu
#define ATTR_VERSION_NAME 0x0101021cu
#define ATTR_VALUE 0x01010024u
#define ATTR_TARGET_SDK 0x01010270u

static void resolve_class(const char *package, const char *name, char *out, size_t cap) {
    if (name[0] == '.') snprintf(out, cap, "%s%s", package, name);
    else if (!strchr(name, '.')) snprintf(out, cap, "%s.%s", package, name);
    else snprintf(out, cap, "%s", name);
}

#define NO_INDEX 0xffffffffu

struct axml {
    struct ha_pool pool;
    const uint8_t *resmap; /* u32[resmap_count] */
    uint32_t resmap_count;
};

/* Attribute name match: by resource ID through the resource map, else by string. */
static int attr_is(const struct axml *x, uint32_t name_idx, uint32_t resid, const char *name) {
    if (name_idx < x->resmap_count) {
        uint32_t id = ha_u32(x->resmap + 4 * (size_t)name_idx);
        if (id != 0) return id == resid;
    }
    char buf[64];
    return ha_pool_get(&x->pool, name_idx, buf, sizeof buf) == 0 && strcmp(buf, name) == 0;
}

struct attr {
    uint32_t name, raw;
    uint8_t type;
    uint32_t data;
};

/* String value of an attribute: the raw string, or a TYPE_STRING value. */
static int attr_str(const struct axml *x, const struct attr *a, char *out, size_t cap) {
    uint32_t idx = a->raw != NO_INDEX ? a->raw : (a->type == TYPE_STRING ? a->data : NO_INDEX);
    if (idx == NO_INDEX) {
        if (cap) out[0] = '\0';
        return -1;
    }
    return ha_pool_get(&x->pool, idx, out, cap);
}

static int attr_int(const struct attr *a, int64_t *v) {
    if (a->type < TYPE_FIRST_INT || a->type > TYPE_LAST_INT) return -1;
    *v = a->type == TYPE_INT_BOOLEAN ? (a->data != 0) : (int64_t)(int32_t)a->data;
    return 0;
}

/* The parser's position in the element tree and what it has collected so far. */
struct manifest_parser {
    struct axml xml;
    struct henge_apk_manifest *out;
    int seen_manifest, have_lib_name;
    uint32_t label_id; /* application label as a resource reference, or 0 */

    int depth;                 /* of the current element; <manifest> is 1 */
    int native_activity_depth; /* of the enclosing NativeActivity, or 0 */
    int activity_depth;        /* of the enclosing <activity>, or 0; the fields below describe it */
    int has_main_action, has_launcher_category;
    char activity_name[256];
};

/* The attributes of one start element (ResXMLTree_attribute[count]). */
struct attrs {
    const uint8_t *first;
    uint16_t stride, count;
};

static struct attr attr_at(const struct attrs *as, uint16_t i) {
    const uint8_t *p = as->first + (size_t)i * as->stride;
    return (struct attr){.name = ha_u32(p + 4), .raw = ha_u32(p + 8), .type = p[15], .data = ha_u32(p + 16)};
}

static void read_manifest_element(struct manifest_parser *p, const struct attrs *as) {
    struct henge_apk_manifest *m = p->out;
    p->seen_manifest = 1;
    for (uint16_t i = 0; i < as->count; i++) {
        struct attr a = attr_at(as, i);
        int64_t v;
        if (attr_is(&p->xml, a.name, 0, "package"))
            attr_str(&p->xml, &a, m->package, sizeof m->package);
        else if (attr_is(&p->xml, a.name, ATTR_VERSION_CODE, "versionCode") && attr_int(&a, &v) == 0)
            m->version_code = v;
        else if (attr_is(&p->xml, a.name, ATTR_VERSION_NAME, "versionName"))
            attr_str(&p->xml, &a, m->version_name, sizeof m->version_name);
    }
}

static void read_uses_sdk(struct manifest_parser *p, const struct attrs *as) {
    for (uint16_t i = 0; i < as->count; i++) {
        struct attr a = attr_at(as, i);
        int64_t v;
        if (attr_is(&p->xml, a.name, ATTR_MIN_SDK, "minSdkVersion") && attr_int(&a, &v) == 0)
            p->out->min_sdk = (int)v;
        else if (attr_is(&p->xml, a.name, ATTR_TARGET_SDK, "targetSdkVersion") && attr_int(&a, &v) == 0)
            p->out->target_sdk = (int)v;
    }
}

static void read_application(struct manifest_parser *p, const struct attrs *as) {
    struct henge_apk_manifest *m = p->out;
    for (uint16_t i = 0; i < as->count; i++) {
        struct attr a = attr_at(as, i);
        int64_t v;
        if (attr_is(&p->xml, a.name, ATTR_HAS_CODE, "hasCode") && attr_int(&a, &v) == 0) {
            m->has_code = v != 0;
        } else if (attr_is(&p->xml, a.name, ATTR_LABEL, "label")) {
            p->label_id = a.type == TYPE_REFERENCE ? a.data : 0;
            if (!p->label_id) attr_str(&p->xml, &a, m->label, sizeof m->label);
        }
    }
}

static void read_activity(struct manifest_parser *p, const struct attrs *as) {
    p->activity_depth = p->depth;
    p->has_main_action = p->has_launcher_category = 0;
    p->activity_name[0] = '\0';
    for (uint16_t i = 0; i < as->count; i++) {
        struct attr a = attr_at(as, i);
        char name[sizeof p->activity_name];
        if (!attr_is(&p->xml, a.name, ATTR_NAME, "name") || attr_str(&p->xml, &a, name, sizeof name) != 0) continue;
        snprintf(p->activity_name, sizeof p->activity_name, "%s", name);
        if (!p->native_activity_depth && strcmp(name, "android.app.NativeActivity") == 0) {
            p->native_activity_depth = p->depth;
            p->out->native_activity = 1;
        }
    }
}

/* Whether android:name of an intent filter's <action> or <category> is `wanted`. */
static int is_named(const struct manifest_parser *p, const struct attrs *as, const char *wanted) {
    for (uint16_t i = 0; i < as->count; i++) {
        struct attr a = attr_at(as, i);
        char name[96];
        if (attr_is(&p->xml, a.name, ATTR_NAME, "name") && attr_str(&p->xml, &a, name, sizeof name) == 0 &&
            strcmp(name, wanted) == 0)
            return 1;
    }
    return 0;
}

/* <meta-data> of a NativeActivity: android.app.lib_name names the library to load. */
static void read_native_meta_data(struct manifest_parser *p, const struct attrs *as) {
    char name[64] = "", value[sizeof p->out->lib_name] = "";
    int has_value = 0;
    for (uint16_t i = 0; i < as->count; i++) {
        struct attr a = attr_at(as, i);
        if (attr_is(&p->xml, a.name, ATTR_NAME, "name"))
            attr_str(&p->xml, &a, name, sizeof name);
        else if (attr_is(&p->xml, a.name, ATTR_VALUE, "value"))
            has_value = attr_str(&p->xml, &a, value, sizeof value) == 0;
    }
    if (has_value && !p->have_lib_name && strcmp(name, "android.app.lib_name") == 0) {
        memcpy(p->out->lib_name, value, sizeof p->out->lib_name);
        p->have_lib_name = 1;
    }
}

/* c is a RES_XML_START_ELEMENT chunk: ResXMLTree_node (16) + ResXMLTree_attrExt (20). */
static int start_element(struct manifest_parser *p, const uint8_t *c, uint16_t hsize, uint32_t csize,
                         char *err, size_t errlen) {
    if (hsize < 16 || csize - hsize < 20)
        return ha_fail(err, errlen, "AndroidManifest.xml: truncated start element");
    const uint8_t *ext = c + hsize;
    char elem[64];
    ha_pool_get(&p->xml.pool, ha_u32(ext + 4), elem, sizeof elem);
    uint16_t start = ha_u16(ext + 8);
    struct attrs as = {.first = ext + start, .stride = ha_u16(ext + 10), .count = ha_u16(ext + 12)};
    if (as.stride < 20 || (uint64_t)hsize + start + (uint64_t)as.stride * as.count > csize)
        return ha_fail(err, errlen, "AndroidManifest.xml: <%s> attributes out of bounds", elem);

    p->depth++;
    if (p->depth == 1 && strcmp(elem, "manifest") == 0)
        read_manifest_element(p, &as);
    else if (strcmp(elem, "uses-sdk") == 0)
        read_uses_sdk(p, &as);
    else if (strcmp(elem, "application") == 0)
        read_application(p, &as);
    else if (strcmp(elem, "activity") == 0)
        read_activity(p, &as);
    else if (p->activity_depth && strcmp(elem, "action") == 0)
        p->has_main_action |= is_named(p, &as, "android.intent.action.MAIN");
    else if (p->activity_depth && strcmp(elem, "category") == 0)
        p->has_launcher_category |= is_named(p, &as, "android.intent.category.LAUNCHER");
    else if (p->native_activity_depth && strcmp(elem, "meta-data") == 0)
        read_native_meta_data(p, &as);
    return 0;
}

static void end_element(struct manifest_parser *p) {
    struct henge_apk_manifest *m = p->out;
    if (p->activity_depth && p->depth == p->activity_depth) {
        /* The first launcher activity wins. */
        if (p->has_main_action && p->has_launcher_category && !m->launcher_activity[0] && p->activity_name[0])
            resolve_class(m->package, p->activity_name, m->launcher_activity, sizeof m->launcher_activity);
        p->activity_depth = 0;
    }
    if (p->depth == p->native_activity_depth) p->native_activity_depth = 0;
    if (p->depth > 0) p->depth--;
}

static int parse_document(struct manifest_parser *p, const uint8_t *buf, size_t len, char *err, size_t errlen) {
    if (len < 8 || ha_u16(buf) != RES_XML || ha_u16(buf + 2) < 8 || ha_u16(buf + 2) > len)
        return ha_fail(err, errlen, "AndroidManifest.xml is not binary XML");
    size_t total = ha_u32(buf + 4) < len ? ha_u32(buf + 4) : len;

    for (size_t off = ha_u16(buf + 2); off + 8 <= total;) {
        const uint8_t *c = buf + off;
        uint16_t type = ha_u16(c), hsize = ha_u16(c + 2);
        uint32_t csize = ha_u32(c + 4);
        if (csize < 8 || hsize < 8 || hsize > csize || csize > total - off)
            return ha_fail(err, errlen, "AndroidManifest.xml: bad chunk at offset %zu", off);
        off += csize;

        switch (type) {
        case RES_STRING_POOL:
            if (!p->xml.pool.chunk && ha_parse_pool(&p->xml.pool, c, csize, hsize) != 0)
                return ha_fail(err, errlen, "AndroidManifest.xml: bad string pool");
            break;
        case RES_XML_RESOURCE_MAP:
            p->xml.resmap = c + hsize;
            p->xml.resmap_count = (csize - hsize) / 4;
            break;
        case RES_XML_START_ELEMENT:
            if (start_element(p, c, hsize, csize, err, errlen) != 0) return -1;
            break;
        case RES_XML_END_ELEMENT:
            end_element(p);
            break;
        }
    }
    if (!p->seen_manifest || !p->out->package[0])
        return ha_fail(err, errlen, "AndroidManifest.xml: no <manifest package>");
    return 0;
}

int henge_apk_read_manifest(const henge_apk *apk, struct henge_apk_manifest *m, char *err, size_t errlen) {
    memset(m, 0, sizeof *m);
    m->has_code = 1;
    long index = henge_apk_find(apk, "AndroidManifest.xml");
    if (index < 0) return ha_fail(err, errlen, "AndroidManifest.xml not found");
    uint8_t *buf;
    size_t len;
    if (henge_apk_extract(apk, (size_t)index, &buf, &len, err, errlen) != 0) return -1;

    struct manifest_parser p = {.out = m};
    int rc = parse_document(&p, buf, len, err, errlen);
    if (rc == 0) {
        if (m->native_activity && !p.have_lib_name) snprintf(m->lib_name, sizeof m->lib_name, "main");
        if (p.label_id) ha_resource_string(apk, p.label_id, m->label, sizeof m->label);
    }
    free(buf);
    return rc;
}
