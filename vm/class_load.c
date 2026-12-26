/* Loading classes: the index of every class_def on the classpath, and building Class structures from
 * DEX data (or from nothing, for array and primitive classes). */
#include "dex/descriptors.h"
#include "dex/dex_read.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the class index: descriptor -> (dex, class_def, loaded class) ---- */

struct class_entry {
    const char *name; /* interned descriptor */
    Dex *dex;
    const uint8_t *def;
    Class *cls;
};

/* The returned pointer is only valid until the next index_find that creates an entry. */
static struct class_entry *index_find(VM *vm, const char *name, int create)
{
    struct class_index *index = &vm->class_index;
    if (create && index->count * 2 >= index->capacity) {
        size_t cap = index->capacity ? index->capacity * 2 : 2048;
        struct class_entry *n = calloc(cap, sizeof *n);
        for (size_t i = 0; i < index->capacity; i++) {
            if (!index->entries[i].name) continue;
            size_t k = vm_hash_str(index->entries[i].name) & (cap - 1);
            while (n[k].name) k = (k + 1) & (cap - 1);
            n[k] = index->entries[i];
        }
        free(index->entries);
        index->entries = n;
        index->capacity = cap;
    }
    if (!index->capacity)
        return NULL;
    size_t k = vm_hash_str(name) & (index->capacity - 1);
    while (index->entries[k].name) {
        if (strcmp(index->entries[k].name, name) == 0)
            return &index->entries[k];
        k = (k + 1) & (index->capacity - 1);
    }
    if (!create)
        return NULL;
    index->count++;
    return &index->entries[k];
}

int vm_add_dex(VM *vm, const uint8_t *data, size_t size, char *err, size_t errlen)
{
    Dex *dex = calloc(1, sizeof *dex);
    if (!dex) {
        snprintf(err, errlen, "out of memory");
        return -1;
    }
    if (dex_open(dex, data, size, err, errlen) != 0) {
        free(dex);
        return -1;
    }
    Dex **dexes = realloc(vm->dexes, (vm->ndex + 1) * sizeof *vm->dexes);
    if (!dexes) {
        dex_close(dex);
        free(dex);
        snprintf(err, errlen, "out of memory");
        return -1;
    }
    vm->dexes = dexes;
    vm->dexes[vm->ndex++] = dex;
    for (uint32_t i = 0; i < dex->nclasses; i++) {
        const uint8_t *def = dex->class_defs + i * 32;
        const char *name = vm_intern(vm, dex_type(dex, rd32(def)));
        struct class_entry *e = index_find(vm, name, 1);
        if (!e->name) { /* the first definition wins, as on a classpath */
            e->name = name;
            e->dex = dex;
            e->def = def;
        }
    }
    return 0;
}

static void add_class(VM *vm, Class *c)
{
    if (vm->nclasses == vm->cap_classes) {
        vm->cap_classes = vm->cap_classes ? vm->cap_classes * 2 : 256;
        vm->classes = realloc(vm->classes, vm->cap_classes * sizeof *vm->classes);
    }
    c->vm = vm;
    vm->classes[vm->nclasses++] = c;
}

/* ---- building a class from its class_def ---- */

static int is_reference(const Field *f) { return f->type == 'L' || f->type == '['; }

static int load_super(VM *vm, Class *c)
{
    uint32_t super_idx = rd32(c->class_def + 8);
    if (super_idx == 0xffffffffu)
        return 0;
    const char *super = dex_type(c->dex, super_idx);
    if (vm_class_name(vm, super) == c->name)
        return 0;
    c->super = vm_find_class(vm, super);
    if (c->super)
        return 0;
    fprintf(stderr, "henge-vm: %s: missing superclass %s\n", c->name, super);
    return -1;
}

static int load_interfaces(VM *vm, Class *c)
{
    uint32_t off = rd32(c->class_def + 12);
    if (!off)
        return 0;
    const uint8_t *list = c->dex->data + off;
    c->ninterfaces = (uint16_t)rd32(list);
    c->interfaces = calloc(c->ninterfaces ? c->ninterfaces : 1, sizeof *c->interfaces);
    for (uint16_t i = 0; i < c->ninterfaces; i++) {
        const char *name = dex_type(c->dex, rd16(list + 4 + i * 2));
        c->interfaces[i] = vm_find_class(vm, name);
        if (!c->interfaces[i]) {
            fprintf(stderr, "henge-vm: %s: missing interface %s\n", c->name, name);
            return -1;
        }
    }
    return 0;
}

/* Statics first (in the order static values are encoded), then instance fields. Advances *p. */
static void load_fields(Class *c, const uint8_t **p, uint32_t nstatic, uint32_t ninst)
{
    Dex *dex = c->dex;
    c->nfields = (uint16_t)(nstatic + ninst);
    c->ninstance = (uint16_t)ninst;
    c->fields = calloc(c->nfields ? c->nfields : 1, sizeof *c->fields);
    c->inst_words = c->super ? c->super->inst_words : 0;
    uint32_t idx = 0;
    for (uint32_t i = 0; i < nstatic + ninst; i++) {
        if (i == nstatic) idx = 0;
        idx += dex_uleb(p);
        const uint8_t *fid = dex->field_ids + idx * 8;
        Field *f = &c->fields[i];
        f->cls = c;
        f->access = dex_uleb(p);
        f->name = dex_string(dex, rd32(fid + 4));
        f->type_desc = dex_type(dex, rd16(fid + 2));
        f->type = f->type_desc[0];
        if (i < nstatic) f->access |= ACC_STATIC;
        uint32_t *words = i < nstatic ? &c->static_words : &c->inst_words;
        f->offset = *words;
        *words += vm_type_words(f->type);
    }
    c->statics = calloc(c->static_words ? c->static_words : 1, 4);
}

/* Inherited reference offsets, then the ones declared here: what the GC scans in an instance. */
static void collect_ref_offsets(Class *c)
{
    const Field *first = c->fields + (c->nfields - c->ninstance), *end = c->fields + c->nfields;
    uint16_t inherited = c->super ? c->super->nref : 0, n = inherited;
    for (const Field *f = first; f < end; f++) n += is_reference(f);
    c->ref_offsets = calloc(n ? n : 1, sizeof *c->ref_offsets);
    if (inherited)
        memcpy(c->ref_offsets, c->super->ref_offsets, inherited * sizeof *c->ref_offsets);
    c->nref = inherited;
    for (const Field *f = first; f < end; f++)
        if (is_reference(f)) c->ref_offsets[c->nref++] = f->offset;
}

static void load_code(Method *m, const uint8_t *code)
{
    m->registers = rd16(code);
    m->ins = rd16(code + 2);
    m->outs = rd16(code + 4);
    m->tries = rd16(code + 6);
    m->insns_size = rd32(code + 12);
    m->insns = (const uint16_t *)(code + 16);
    if (m->tries)
        m->tries_data = code + 16 + (size_t)m->insns_size * 2 + ((m->insns_size & 1) ? 2 : 0);
}

static void load_methods(VM *vm, Class *c, const uint8_t **p, uint32_t ndirect, uint32_t nvirtual)
{
    Dex *dex = c->dex;
    c->nmethods = (uint16_t)(ndirect + nvirtual);
    c->methods = calloc(c->nmethods ? c->nmethods : 1, sizeof *c->methods);
    uint32_t idx = 0;
    for (uint32_t i = 0; i < ndirect + nvirtual; i++) {
        if (i == ndirect) idx = 0;
        idx += dex_uleb(p);
        const uint8_t *mid = dex->method_ids + idx * 8;
        Method *m = &c->methods[i];
        m->cls = c;
        m->dex = dex;
        m->access = dex_uleb(p);
        uint32_t code_off = dex_uleb(p);
        m->name = dex_string(dex, rd32(mid + 4));
        m->sig = vm_dex_signature(vm, dex, idx);
        m->shorty = dex_string(dex, rd32(dex->proto_ids + rd16(mid + 2) * 12));
        m->arg_words = vm_sig_arg_words(m->sig, (m->access & ACC_STATIC) != 0);
        if (code_off)
            load_code(m, dex->data + code_off);
        if (m->access & (ACC_NATIVE | ACC_CONSTRUCTOR))
            m->native = vm_find_native(vm, c->name, m->sig);
    }
}

static void build_vtable(Class *c)
{
    size_t cap = (c->super ? c->super->nvtable : 0) + c->nmethods + 8;
    for (uint16_t i = 0; i < c->ninterfaces; i++)
        cap += c->interfaces[i]->nvtable;
    Method **vt = malloc((cap ? cap : 1) * sizeof *vt);
    size_t n = 0;
    if (c->super)
        for (uint16_t i = 0; i < c->super->nvtable; i++) vt[n++] = c->super->vtable[i];
    for (uint16_t i = 0; i < c->nmethods; i++) {
        Method *m = &c->methods[i];
        if (m->access & (ACC_STATIC | ACC_PRIVATE | ACC_CONSTRUCTOR))
            continue;
        size_t k;
        for (k = 0; k < n; k++)
            if (vt[k]->sig == m->sig) { vt[k] = m; break; }
        if (k == n) vt[n++] = m;
    }
    for (uint16_t j = 0; j < c->ninterfaces; j++) {
        Class *ic = c->interfaces[j];
        for (uint16_t i = 0; i < ic->nvtable; i++) {
            Method *im = ic->vtable[i];
            if ((im->access & ACC_ABSTRACT) && !(c->access & ACC_INTERFACE))
                continue;
            size_t k;
            for (k = 0; k < n; k++)
                if (vt[k]->sig == im->sig) break;
            if (k == n) vt[n++] = im;
        }
    }
    c->vtable = vt;
    c->nvtable = (uint16_t)n;
}

static Class *load_class(VM *vm, const char *name, Dex *dex, const uint8_t *def)
{
    Class *c = calloc(1, sizeof *c);
    c->name = name;
    c->dex = dex;
    c->class_def = def;
    c->access = rd32(def + 4);
    if (load_super(vm, c) != 0 || load_interfaces(vm, c) != 0) {
        free(c->interfaces);
        free(c);
        return NULL;
    }
    uint32_t static_values = rd32(def + 28), data = rd32(def + 24);
    c->static_values = static_values ? dex->data + static_values : NULL;

    const uint8_t *p = data ? dex->data + data : NULL;
    uint32_t nstatic = p ? dex_uleb(&p) : 0, ninst = p ? dex_uleb(&p) : 0;
    uint32_t ndirect = p ? dex_uleb(&p) : 0, nvirtual = p ? dex_uleb(&p) : 0;
    load_fields(c, &p, nstatic, ninst);
    collect_ref_offsets(c);
    load_methods(vm, c, &p, ndirect, nvirtual);
    build_vtable(c);
    c->state = CLASS_LINKED;
    index_find(vm, name, 1)->cls = c;
    add_class(vm, c);
    return c;
}

/* ---- lookup ---- */

Class *vm_array_class(VM *vm, const char *descriptor)
{
    descriptor = vm_class_name(vm, descriptor);
    struct class_entry *e = index_find(vm, descriptor, 0);
    if (e && e->cls)
        return e->cls;
    Class *component = NULL;
    if (descriptor[1] == 'L' || descriptor[1] == '[')
        component = vm_find_class(vm, descriptor + 1);
    Class *c = calloc(1, sizeof *c);
    c->name = descriptor;
    c->array_kind = descriptor[1];
    c->access = ACC_PUBLIC | ACC_FINAL;
    c->super = vm->cls_object;
    c->state = CLASS_INITIALIZED;
    c->component = component;
    if (c->super) {
        c->vtable = c->super->vtable;
        c->nvtable = c->super->nvtable;
    }
    e = index_find(vm, descriptor, 1);
    e->name = descriptor;
    e->cls = c;
    add_class(vm, c);
    return c;
}

Class *vm_find_class(VM *vm, const char *descriptor)
{
    if (descriptor[0] == '[')
        return vm_array_class(vm, descriptor);
    const char *name = vm_class_name(vm, descriptor);
    struct class_entry *e = index_find(vm, name, 0);
    if (!e)
        return NULL;
    if (e->cls)
        return e->cls;
    return load_class(vm, e->name, e->dex, e->def);
}

/* ---- primitive classes (int.class, void.class, ...) ---- */

Class *vm_primitive_class(VM *vm, char desc)
{
    if ((unsigned char)desc >= 128) return NULL;
    if (vm->primitives[(unsigned char)desc])
        return vm->primitives[(unsigned char)desc];
    Class *c = calloc(1, sizeof *c);
    char name[2] = {desc, 0};
    c->name = vm_intern(vm, name);
    c->access = ACC_PUBLIC | ACC_FINAL | ACC_ABSTRACT;
    c->state = CLASS_INITIALIZED;
    vm->primitives[(unsigned char)desc] = c;
    add_class(vm, c);
    return c;
}
