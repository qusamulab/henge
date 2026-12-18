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

int henge_apk_read_manifest(const henge_apk *apk, struct henge_apk_manifest *m, char *err, size_t errlen) {
    memset(m, 0, sizeof *m);
    m->has_code = 1;
    long mi = henge_apk_find(apk, "AndroidManifest.xml");
    if (mi < 0) return ha_fail(err, errlen, "AndroidManifest.xml not found");
    uint8_t *buf;
    size_t len;
    if (henge_apk_extract(apk, (size_t)mi, &buf, &len, err, errlen) != 0) return -1;

    int rc = -1;
    uint32_t label_id = 0;
    struct axml x;
    memset(&x, 0, sizeof x);
    if (len < 8 || ha_u16(buf) != RES_XML || ha_u16(buf + 2) < 8 || ha_u16(buf + 2) > len) {
        ha_fail(err, errlen, "AndroidManifest.xml is not binary XML");
        goto out;
    }
    size_t total = ha_u32(buf + 4) < len ? ha_u32(buf + 4) : len;

    int depth = 0, native_depth = 0, have_lib_name = 0, seen_manifest = 0;
    int activity_depth = 0, act_main = 0, act_launcher = 0;
    char act_name[256] = "";
    for (size_t off = ha_u16(buf + 2); off + 8 <= total;) {
        const uint8_t *c = buf + off;
        uint16_t type = ha_u16(c), hsize = ha_u16(c + 2);
        uint32_t csize = ha_u32(c + 4);
        if (csize < 8 || hsize < 8 || hsize > csize || csize > total - off) {
            ha_fail(err, errlen, "AndroidManifest.xml: bad chunk at offset %zu", off);
            goto out;
        }
        off += csize;

        if (type == RES_STRING_POOL) {
            if (!x.pool.chunk && ha_parse_pool(&x.pool, c, csize, hsize) != 0) {
                ha_fail(err, errlen, "AndroidManifest.xml: bad string pool");
                goto out;
            }
            continue;
        }
        if (type == RES_XML_RESOURCE_MAP) {
            x.resmap = c + hsize;
            x.resmap_count = (csize - hsize) / 4;
            continue;
        }
        if (type == RES_XML_END_ELEMENT) {
            if (activity_depth && depth == activity_depth) {
                if (act_main && act_launcher && !m->launcher_activity[0] && act_name[0])
                    resolve_class(m->package, act_name, m->launcher_activity, sizeof m->launcher_activity);
                activity_depth = 0;
            }
            if (depth == native_depth) native_depth = 0;
            if (depth > 0) depth--;
            continue;
        }
        if (type != RES_XML_START_ELEMENT) continue;

        /* ResXMLTree_node (16) + ResXMLTree_attrExt (20) */
        if (hsize < 16 || csize - hsize < 20) {
            ha_fail(err, errlen, "AndroidManifest.xml: truncated start element");
            goto out;
        }
        depth++;
        const uint8_t *ext = c + hsize;
        char elem[64];
        ha_pool_get(&x.pool, ha_u32(ext + 4), elem, sizeof elem);
        uint16_t astart = ha_u16(ext + 8), asize = ha_u16(ext + 10), acount = ha_u16(ext + 12);
        if (asize < 20 || (uint64_t)hsize + astart + (uint64_t)asize * acount > csize) {
            ha_fail(err, errlen, "AndroidManifest.xml: <%s> attributes out of bounds", elem);
            goto out;
        }

        int is_manifest = depth == 1 && strcmp(elem, "manifest") == 0;
        int is_activity = strcmp(elem, "activity") == 0;
        int is_action = activity_depth && strcmp(elem, "action") == 0;
        int is_category = activity_depth && strcmp(elem, "category") == 0;
        if (is_activity) { activity_depth = depth; act_main = act_launcher = 0; act_name[0] = 0; }
        int is_meta = native_depth && strcmp(elem, "meta-data") == 0;
        char meta_name[64] = "", meta_value[sizeof m->lib_name] = "";
        int meta_has_value = 0;
        if (is_manifest) seen_manifest = 1;

        for (uint16_t ai = 0; ai < acount; ai++) {
            const uint8_t *ap = ext + astart + (size_t)ai * asize;
            struct attr a = {ha_u32(ap + 4), ha_u32(ap + 8), ap[15], ha_u32(ap + 16)};
            int64_t v;
            if (is_manifest) {
                if (attr_is(&x, a.name, 0, "package")) attr_str(&x, &a, m->package, sizeof m->package);
                else if (attr_is(&x, a.name, ATTR_VERSION_CODE, "versionCode") && attr_int(&a, &v) == 0)
                    m->version_code = v;
                else if (attr_is(&x, a.name, ATTR_VERSION_NAME, "versionName"))
                    attr_str(&x, &a, m->version_name, sizeof m->version_name);
            } else if (strcmp(elem, "uses-sdk") == 0) {
                if (attr_is(&x, a.name, ATTR_MIN_SDK, "minSdkVersion") && attr_int(&a, &v) == 0)
                    m->min_sdk = (int)v;
                else if (attr_is(&x, a.name, ATTR_TARGET_SDK, "targetSdkVersion") && attr_int(&a, &v) == 0)
                    m->target_sdk = (int)v;
            } else if (strcmp(elem, "application") == 0) {
                if (attr_is(&x, a.name, ATTR_HAS_CODE, "hasCode") && attr_int(&a, &v) == 0)
                    m->has_code = v != 0;
                else if (attr_is(&x, a.name, ATTR_LABEL, "label")) {
                    label_id = a.type == TYPE_REFERENCE ? a.data : 0;
                    if (!label_id) attr_str(&x, &a, m->label, sizeof m->label);
                }
            } else if (is_action || is_category) {
                char v[96];
                if (attr_is(&x, a.name, ATTR_NAME, "name") && attr_str(&x, &a, v, sizeof v) == 0) {
                    if (is_action && strcmp(v, "android.intent.action.MAIN") == 0) act_main = 1;
                    if (is_category && strcmp(v, "android.intent.category.LAUNCHER") == 0) act_launcher = 1;
                }
            } else if (is_activity) {
                char name[256];
                if (attr_is(&x, a.name, ATTR_NAME, "name") && attr_str(&x, &a, name, sizeof name) == 0) {
                    snprintf(act_name, sizeof act_name, "%s", name);
                    if (!native_depth && strcmp(name, "android.app.NativeActivity") == 0) {
                        native_depth = depth;
                        m->native_activity = 1;
                    }
                }
            } else if (is_meta) {
                if (attr_is(&x, a.name, ATTR_NAME, "name")) attr_str(&x, &a, meta_name, sizeof meta_name);
                else if (attr_is(&x, a.name, ATTR_VALUE, "value"))
                    meta_has_value = attr_str(&x, &a, meta_value, sizeof meta_value) == 0;
            }
        }
        if (is_meta && meta_has_value && !have_lib_name && strcmp(meta_name, "android.app.lib_name") == 0) {
            memcpy(m->lib_name, meta_value, sizeof m->lib_name);
            have_lib_name = 1;
        }
    }
    if (!seen_manifest || !m->package[0]) {
        ha_fail(err, errlen, "AndroidManifest.xml: no <manifest package>");
        goto out;
    }
    if (m->native_activity && !have_lib_name) snprintf(m->lib_name, sizeof m->lib_name, "main");
    if (label_id) ha_resource_string(apk, label_id, m->label, sizeof m->label);
    rc = 0;
out:
    free(buf);
    return rc;
}
