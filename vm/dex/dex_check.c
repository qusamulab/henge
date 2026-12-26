/* Lists the classes, methods and fields that DEX files refer to and nothing defines. The files come from
 * APKs that have not been run, so unlike the VM's own reader (dex.c) this one checks every access.
 * scripts/check-dex.py is the same check for the command line; tests/test_library.swift compares the two. */
#define _DARWIN_C_SOURCE
#include "../vm.h"
#include "dex_read.h"
#include "henge/dex_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEX 100
#define NO_INDEX 0xffffffffu

/* ---- strings as small numbers; 0 = none ---- */

struct names {
    char **text; /* by number */
    uint32_t count, cap;
    uint32_t *slots; /* open addressing; capacity is a power of two */
    uint32_t nslots;
};

/* A defined member: class, name and type or prototype. */
struct member { uint32_t owner, name, signature; int is_method; };

struct class_def { uint32_t nparents, *parents; }; /* parents NULL: not defined */

struct dex_file {
    const uint8_t *data;
    size_t size;
    uint32_t nstrings, ntypes, nprotos, nfields, nmethods, nclasses;
    uint32_t strings, types, protos, fields, methods, classes; /* offsets */
    uint32_t *string_names, *type_names, *proto_names;
};

struct check {
    struct names names;
    struct class_def *classes; /* by name number */
    uint32_t nclasses;
    struct member *members; /* a set, like names.slots; owner 0 = free */
    size_t nmembers, cap_members;
    char **missing;
    size_t nmissing, cap_missing;
    const char *error;
};

static void *must(void *p) { if (!p) abort(); return p; }

static uint32_t hash_bytes(const char *s, size_t n)
{
    uint32_t h = 2166136261u;
    while (n--) h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}

static uint32_t name_of(struct names *names, const char *s, size_t n)
{
    if ((names->count + 1) * 2 > names->nslots) {
        uint32_t size = names->nslots ? names->nslots * 2 : 1u << 14;
        free(names->slots);
        names->slots = must(calloc(size, sizeof *names->slots));
        names->nslots = size;
        for (uint32_t i = 1; i <= names->count; i++) {
            uint32_t at = hash_bytes(names->text[i], strlen(names->text[i])) & (size - 1);
            while (names->slots[at]) at = (at + 1) & (size - 1);
            names->slots[at] = i;
        }
    }
    uint32_t at = hash_bytes(s, n) & (names->nslots - 1);
    for (; names->slots[at]; at = (at + 1) & (names->nslots - 1)) {
        const char *known = names->text[names->slots[at]];
        if (strncmp(known, s, n) == 0 && !known[n]) return names->slots[at];
    }
    if (names->count + 1 >= names->cap) {
        names->cap = names->cap ? names->cap * 2 : 1u << 13;
        names->text = must(realloc(names->text, names->cap * sizeof *names->text));
    }
    names->text[++names->count] = must(strndup(s, n));
    return names->slots[at] = names->count;
}

/* ---- reading; anything outside the file reads as 0 and sets c->error ---- */

static const uint8_t *bytes_at(struct check *c, const struct dex_file *d, uint64_t pos, uint64_t n)
{
    if (pos + n <= d->size) return d->data + pos;
    c->error = "a DEX file refers to data outside itself";
    return NULL;
}
static uint32_t u32(struct check *c, const struct dex_file *d, uint64_t pos) { const uint8_t *p = bytes_at(c, d, pos, 4); return p ? rd32(p) : 0; }
static uint32_t u16(struct check *c, const struct dex_file *d, uint64_t pos) { const uint8_t *p = bytes_at(c, d, pos, 2); return p ? rd16(p) : 0; }

static uint32_t uleb(struct check *c, const struct dex_file *d, uint64_t *pos)
{
    uint32_t value = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        const uint8_t *p = bytes_at(c, d, (*pos)++, 1);
        if (!p) return 0;
        value |= (uint32_t)(*p & 0x7f) << shift;
        if (!(*p & 0x80)) return value;
    }
    c->error = "a DEX file has an invalid number";
    return 0;
}

static uint32_t pick(struct check *c, const uint32_t *names, uint32_t count, uint32_t i)
{
    if (i < count) return names[i];
    c->error = "a DEX file has an invalid index";
    return 0;
}

static uint32_t table(struct check *c, const struct dex_file *d, uint32_t header, uint32_t width, uint32_t *offset)
{
    uint32_t count = u32(c, d, header);
    *offset = u32(c, d, header + 4);
    return bytes_at(c, d, *offset, (uint64_t)count * width) ? count : 0;
}

/* (parameters)return as one name */
static uint32_t read_proto(struct check *c, const struct dex_file *d, uint64_t pos)
{
    uint32_t list = u32(c, d, pos + 8), count = list ? u32(c, d, list) : 0;
    if (count > 255) { c->error = "a DEX file has an invalid prototype"; return 0; }
    uint32_t parts[256];
    size_t size = 3;
    for (uint32_t i = 0; i <= count; i++) {
        parts[i] = pick(c, d->type_names, d->ntypes, i < count ? u16(c, d, list + 4 + 2ull * i) : u32(c, d, pos + 4));
        if (c->error) return 0;
        size += strlen(c->names.text[parts[i]]);
    }
    char *text = must(malloc(size)), *p = text;
    *p++ = '(';
    for (uint32_t i = 0; i <= count; i++) {
        if (i == count) *p++ = ')';
        p = stpcpy(p, c->names.text[parts[i]]);
    }
    uint32_t name = name_of(&c->names, text, (size_t)(p - text));
    free(text);
    return name;
}

static void open_dex(struct check *c, struct dex_file *d, const uint8_t *data, size_t size)
{
    *d = (struct dex_file){.data = data, .size = size};
    if (size < 112 || memcmp(data, "dex\n", 4) != 0 || rd32(data + 32) != size || rd32(data + 36) != 112 || rd32(data + 40) != 0x12345678) {
        c->error = "not a complete DEX file";
        return;
    }
    d->nstrings = table(c, d, 56, 4, &d->strings);
    d->ntypes = table(c, d, 64, 4, &d->types);
    d->nprotos = table(c, d, 72, 12, &d->protos);
    d->nfields = table(c, d, 80, 8, &d->fields);
    d->nmethods = table(c, d, 88, 8, &d->methods);
    d->nclasses = table(c, d, 96, 32, &d->classes);
    d->string_names = must(calloc(d->nstrings + 1ull, 4));
    d->type_names = must(calloc(d->ntypes + 1ull, 4));
    d->proto_names = must(calloc(d->nprotos + 1ull, 4));
    for (uint32_t i = 0; i < d->nstrings && !c->error; i++) {
        uint64_t pos = u32(c, d, d->strings + 4ull * i);
        uleb(c, d, &pos);
        const uint8_t *end = pos < size ? memchr(data + pos, 0, size - pos) : NULL;
        if (!end) c->error = "a DEX file has an unterminated string";
        else d->string_names[i] = name_of(&c->names, (const char *)data + pos, (size_t)(end - data - pos));
    }
    for (uint32_t i = 0; i < d->ntypes && !c->error; i++)
        d->type_names[i] = pick(c, d->string_names, d->nstrings, u32(c, d, d->types + 4ull * i));
    for (uint32_t i = 0; i < d->nprotos && !c->error; i++)
        d->proto_names[i] = read_proto(c, d, d->protos + 12ull * i);
}

/* Entry i of the field (is_method 0) or method table: owner, name and signature. */
static struct member reference(struct check *c, const struct dex_file *d, int is_method, uint32_t i)
{
    struct member m = {.is_method = is_method};
    if (i >= (is_method ? d->nmethods : d->nfields)) { c->error = "a DEX file has an invalid index"; return m; }
    uint64_t pos = (is_method ? d->methods : d->fields) + 8ull * i;
    m.owner = pick(c, d->type_names, d->ntypes, u16(c, d, pos));
    m.signature = is_method ? pick(c, d->proto_names, d->nprotos, u16(c, d, pos + 2)) : pick(c, d->type_names, d->ntypes, u16(c, d, pos + 2));
    m.name = pick(c, d->string_names, d->nstrings, u32(c, d, pos + 4));
    return m;
}

/* ---- definitions ---- */

static struct member *find_slot(struct member *set, size_t cap, const struct member *m)
{
    size_t at = (m->owner * 31u + m->name) * 2654435761u + m->signature * 40503u + (unsigned)m->is_method;
    for (at &= cap - 1; set[at].owner; at = (at + 1) & (cap - 1))
        if (set[at].owner == m->owner && set[at].name == m->name && set[at].signature == m->signature && set[at].is_method == m->is_method) break;
    return &set[at];
}

static void add_member(struct check *c, const struct member *m)
{
    if ((c->nmembers + 1) * 2 > c->cap_members) {
        size_t cap = c->cap_members ? c->cap_members * 2 : 1u << 15;
        struct member *grown = must(calloc(cap, sizeof *grown));
        for (size_t i = 0; i < c->cap_members; i++)
            if (c->members[i].owner) *find_slot(grown, cap, &c->members[i]) = c->members[i];
        free(c->members);
        c->members = grown;
        c->cap_members = cap;
    }
    struct member *slot = find_slot(c->members, c->cap_members, m);
    if (!slot->owner) c->nmembers++;
    *slot = *m;
}

static struct class_def *class_named(struct check *c, uint32_t name)
{
    if (name >= c->nclasses) {
        uint32_t n = c->names.cap > name ? c->names.cap : name + 1;
        c->classes = must(realloc(c->classes, n * sizeof *c->classes));
        memset(c->classes + c->nclasses, 0, (n - c->nclasses) * sizeof *c->classes);
        c->nclasses = n;
    }
    return &c->classes[name];
}

/* Records the classes a file defines; the first definition of a class counts. */
static void define_classes(struct check *c, const struct dex_file *d)
{
    for (uint32_t i = 0; i < d->nclasses && !c->error; i++) {
        uint64_t pos = d->classes + 32ull * i;
        struct class_def *def = class_named(c, pick(c, d->type_names, d->ntypes, u32(c, d, pos)));
        if (c->error || def->parents) continue;
        uint32_t super = u32(c, d, pos + 8), list = u32(c, d, pos + 12), count = list ? u32(c, d, list) : 0;
        if (count > d->ntypes) { c->error = "a DEX file has an invalid class"; return; }
        def->parents = must(calloc(count + 1ull, 4));
        if (super != NO_INDEX) def->parents[def->nparents++] = pick(c, d->type_names, d->ntypes, super);
        for (uint32_t k = 0; k < count; k++) def->parents[def->nparents++] = pick(c, d->type_names, d->ntypes, u16(c, d, list + 4 + 2ull * k));

        uint64_t at = u32(c, d, pos + 24);
        if (!at) continue;
        uint32_t counts[4]; /* static fields, instance fields, direct methods, virtual methods */
        for (int g = 0; g < 4; g++) counts[g] = uleb(c, d, &at);
        for (int g = 0; g < 4; g++) {
            for (uint32_t k = 0, index = 0; k < counts[g] && !c->error; k++) {
                index += uleb(c, d, &at);
                uleb(c, d, &at);             /* access flags */
                if (g >= 2) uleb(c, d, &at); /* code offset */
                struct member m = reference(c, d, g >= 2, index);
                if (!c->error) add_member(c, &m);
            }
        }
    }
}

/* ---- references ---- */

/* The class behind an array type, or 0 for a primitive. */
static uint32_t element(struct check *c, uint32_t type)
{
    const char *s = c->names.text[type], *e = s + strspn(s, "[");
    if (e[0] && !e[1] && strchr("VZBCSIJFD", e[0])) return 0;
    return e == s ? type : name_of(&c->names, e, strlen(e));
}

static int has_class(struct check *c, uint32_t type)
{
    uint32_t name = element(c, type);
    return !name || class_named(c, name)->parents != NULL;
}

/* Whether the class or one of its supertypes defines the member. */
static int has_member(struct check *c, struct member m, unsigned depth)
{
    if (depth > 64) return 0;
    struct class_def def = *class_named(c, m.owner);
    if (!def.parents) return 0;
    if (c->cap_members && find_slot(c->members, c->cap_members, &m)->owner) return 1;
    if (c->names.text[m.name][0] == '<') return 0; /* constructors are not inherited */
    for (uint32_t i = 0; i < def.nparents; i++) {
        struct member inherited = m;
        inherited.owner = def.parents[i];
        if (has_member(c, inherited, depth + 1)) return 1;
    }
    return 0;
}

static void add_missing(struct check *c, char *line)
{
    if (c->nmissing == c->cap_missing) {
        c->cap_missing = c->cap_missing ? c->cap_missing * 2 : 256;
        c->missing = must(realloc(c->missing, c->cap_missing * sizeof *c->missing));
    }
    c->missing[c->nmissing++] = must(line);
}

/* Metadata annotations, which the VM ignores. */
static int is_metadata(const char *type)
{
    static const char *const names[] = {"AnnotationDefault;", "EnclosingClass;", "EnclosingMethod;", "InnerClass;", "MemberClasses;",
                                        "MethodParameters;", "Signature;", "SourceDebugExtension;", "Throws;"};
    static const char package[] = "Ldalvik/annotation/";
    if (strncmp(type, package, sizeof package - 1) != 0) return 0;
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (strcmp(type + sizeof package - 1, names[i]) == 0) return 1;
    return 0;
}

static void check_references(struct check *c, const struct dex_file *d)
{
    uint32_t object = name_of(&c->names, "Ljava/lang/Object;", 18);
    char *line;
    for (uint32_t i = 0; i < d->ntypes; i++) {
        const char *type = c->names.text[d->type_names[i]];
        if (is_metadata(type) || has_class(c, d->type_names[i])) continue;
        if (asprintf(&line, "class %s", c->names.text[d->type_names[i]]) >= 0) add_missing(c, line);
    }
    for (int is_method = 0; is_method < 2; is_method++) {
        for (uint32_t i = 0; i < (is_method ? d->nmethods : d->nfields); i++) {
            struct member m = reference(c, d, is_method, i), found = m;
            if (c->error) return;
            if (!has_class(c, m.owner)) continue;
            if (c->names.text[m.owner][0] == '[') found.owner = object;
            if (has_member(c, found, 0)) continue;
            if (asprintf(&line, "%s %s->%s%s", is_method ? "method" : "field", c->names.text[m.owner], c->names.text[m.name],
                         c->names.text[m.signature]) >= 0) add_missing(c, line);
        }
    }
}

static int compare_lines(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Sorted lines without duplicates. */
static char *join_missing(struct check *c)
{
    size_t size = 1, kept = 0;
    if (c->nmissing) qsort(c->missing, c->nmissing, sizeof *c->missing, compare_lines);
    for (size_t i = 0; i < c->nmissing; i++) {
        if (kept && strcmp(c->missing[kept - 1], c->missing[i]) == 0) { free(c->missing[i]); continue; }
        size += strlen(c->missing[i]) + 1;
        c->missing[kept++] = c->missing[i];
    }
    c->nmissing = kept;
    char *text = must(malloc(size)), *p = text;
    for (size_t i = 0; i < kept; i++) {
        p = stpcpy(p, c->missing[i]);
        *p++ = '\n';
    }
    *p = 0;
    return text;
}

char *henge_dex_check_mem(const unsigned char *const *data, const size_t *sizes, size_t count, char *err, size_t errlen)
{
    enum { BOOT = 2 };
    if (count > MAX_DEX) { snprintf(err, errlen, "too many DEX files"); return NULL; }
    struct check c = {0};
    struct dex_file *files = must(calloc(count + BOOT, sizeof *files));
    size_t core_size, android_size;
    const uint8_t *core = vm_core_dex(&core_size), *android = vm_android_dex(&android_size);
    open_dex(&c, &files[0], core, core_size);
    if (!c.error) open_dex(&c, &files[1], android, android_size);
    for (size_t i = 0; i < count && !c.error; i++) open_dex(&c, &files[BOOT + i], data[i], sizes[i]);
    for (size_t i = 0; i < count + BOOT && !c.error; i++) define_classes(&c, &files[i]);
    for (size_t i = 0; i < count && !c.error; i++) check_references(&c, &files[BOOT + i]);

    char *text = NULL;
    if (c.error) snprintf(err, errlen, "%s", c.error);
    else text = join_missing(&c);
    for (size_t i = 0; i < c.nmissing; i++) free(c.missing[i]);
    free(c.missing);
    for (size_t i = 0; i < count + BOOT; i++) {
        free(files[i].string_names);
        free(files[i].type_names);
        free(files[i].proto_names);
    }
    free(files);
    for (uint32_t i = 0; i < c.nclasses; i++) free(c.classes[i].parents);
    free(c.classes);
    free(c.members);
    for (uint32_t i = 1; i <= c.names.count; i++) free(c.names.text[i]);
    free(c.names.text);
    free(c.names.slots);
    return text;
}

char *henge_dex_check(const henge_apk *apk, char *err, size_t errlen)
{
    uint8_t *data[MAX_DEX];
    size_t sizes[MAX_DEX], count = 0;
    char *text = NULL;
    while (count < MAX_DEX) {
        char name[32] = "classes.dex";
        if (count) snprintf(name, sizeof name, "classes%zu.dex", count + 1);
        long entry = henge_apk_find(apk, name);
        if (entry < 0) break;
        if (henge_apk_extract(apk, (size_t)entry, &data[count], &sizes[count], err, errlen) != 0) goto out;
        count++;
    }
    if (count) text = henge_dex_check_mem((const uint8_t *const *)data, sizes, count, err, errlen);
    else snprintf(err, errlen, "the APK has no classes.dex");
out:
    while (count) free(data[--count]);
    return text;
}
