/* DEX class loading, linking, member lookup and initialization. */
#include "descriptors.h"
#include "dex_read.h"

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

/* ---- class lookup ---- */

static void add_class(VM *vm, Class *c)
{
    if (vm->nclasses == vm->cap_classes) {
        vm->cap_classes = vm->cap_classes ? vm->cap_classes * 2 : 256;
        vm->classes = realloc(vm->classes, vm->cap_classes * sizeof *vm->classes);
    }
    c->vm = vm;
    vm->classes[vm->nclasses++] = c;
}

static Class *load_class(VM *vm, const char *name, Dex *dex, const uint8_t *def);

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
    c->state = 3;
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

Class *vm_resolve_type_slow(Thread *t, Dex *dex, uint32_t type_idx)
{
    Class *c = dex->classes_by_type[type_idx];
    if (c)
        return c;
    c = vm_find_class(t->vm, dex_type(dex, type_idx));
    if (!c) {
        vm_throw(t, "Ljava/lang/NoClassDefFoundError;", dex_type(dex, type_idx));
        return NULL;
    }
    dex->classes_by_type[type_idx] = c;
    return c;
}

static Method *find_declared(Class *c, const char *sig)
{
    for (uint16_t i = 0; i < c->nmethods; i++)
        if (c->methods[i].sig == sig) return &c->methods[i];
    return NULL;
}

/* Same name and parameters, any return type: a call compiled against a covariant override
 * (FloatBuffer.position(int) returning FloatBuffer) still finds the inherited method. */
static Method *find_loose(Class *c, const char *sig)
{
    const char *close = strchr(sig, ')');
    size_t n = close ? (size_t)(close - sig) + 1 : strlen(sig);
    for (Class *k = c; k; k = k->super)
        for (uint16_t i = 0; i < k->nmethods; i++)
            if (strncmp(k->methods[i].sig, sig, n) == 0) return &k->methods[i];
    return NULL;
}

static Method *find_in_hierarchy(Class *c, const char *sig)
{
    for (Class *k = c; k; k = k->super) {
        Method *m = find_declared(k, sig);
        if (m) return m;
    }
    for (Class *k = c; k; k = k->super)
        for (uint16_t i = 0; i < k->ninterfaces; i++) {
            Method *m = find_in_hierarchy(k->interfaces[i], sig);
            if (m) return m;
        }
    return NULL;
}

Method *vm_find_method(Class *cls, const char *name, const char *proto)
{
    return find_in_hierarchy(cls, vm_signature(cls->vm, name, proto));
}

/* Resolves the method a method_id names (declared in, or inherited by, the named class). */
Method *vm_resolve_method_slow(Thread *t, Dex *dex, uint32_t method_idx)
{
    Method *m = dex->res_methods[method_idx];
    if (m)
        return m;
    const uint8_t *mid = dex->method_ids + method_idx * 8;
    Class *c = vm_resolve_type(t, dex, rd16(mid));
    if (!c)
        return NULL;
    const char *sig = vm_dex_signature(t->vm, dex, method_idx);
    m = find_in_hierarchy(c, sig);
    if (!m) m = find_loose(c, sig);
    if (!m && c->array_kind) /* methods on arrays (clone, getClass, ...) come from Object */
        m = find_in_hierarchy(t->vm->cls_object, sig);
    if (!m) {
        char msg[512];
        snprintf(msg, sizeof msg, "%s.%s", c->name, sig);
        vm_throw(t, "Ljava/lang/NoSuchMethodError;", msg);
        return NULL;
    }
    dex->res_methods[method_idx] = m;
    return m;
}

/* Field resolution: declared in the named class or inherited. */
Field *vm_resolve_field_slow(Thread *t, Dex *dex, uint32_t field_idx)
{
    Field *f = dex->res_fields[field_idx];
    if (f)
        return f;
    const uint8_t *fid = dex->field_ids + field_idx * 8;
    Class *c = vm_resolve_type(t, dex, rd16(fid));
    if (!c)
        return NULL;
    const char *name = dex_string(dex, rd32(fid + 4));
    for (Class *k = c; k && !f; k = k->super) {
        for (uint16_t i = 0; i < k->nfields; i++)
            if (strcmp(k->fields[i].name, name) == 0) { f = &k->fields[i]; break; }
        if (!f)
            for (uint16_t j = 0; j < k->ninterfaces && !f; j++)
                for (uint16_t i = 0; i < k->interfaces[j]->nfields; i++)
                    if (strcmp(k->interfaces[j]->fields[i].name, name) == 0) { f = &k->interfaces[j]->fields[i]; break; }
    }
    if (!f) {
        char msg[512];
        snprintf(msg, sizeof msg, "%s.%s", c->name, name);
        vm_throw(t, "Ljava/lang/NoSuchFieldError;", msg);
        return NULL;
    }
    dex->res_fields[field_idx] = f;
    return f;
}

uint32_t vm_field_offset(Class *c, const char *name)
{
    for (Class *k = c; k; k = k->super)
        for (uint16_t i = 0; i < k->nfields; i++)
            if (!(k->fields[i].access & ACC_STATIC) && strcmp(k->fields[i].name, name) == 0)
                return k->fields[i].offset;
    return UINT32_MAX;
}

/* ---- virtual dispatch ---- */

Method *vm_lookup_virtual(Class *cls, const char *sig)
{
    size_t slot = (((uintptr_t)cls >> 4) ^ ((uintptr_t)sig >> 3)) & (VM_METHOD_CACHE_SIZE - 1);
    struct method_cache_entry *cached = &cls->vm->method_cache[slot];
    if (cached->cls == cls && cached->sig == sig)
        return cached->method;
    Method *found = NULL;
    for (uint16_t i = 0; i < cls->nvtable; i++)
        if (cls->vtable[i]->sig == sig) { found = cls->vtable[i]; break; }
    cached->cls = cls;
    cached->sig = sig;
    cached->method = found;
    return found;
}

int vm_instance_of(Class *k, Class *target)
{
    if (k == target || target == k->vm->cls_object)
        return 1;
    if (k->array_kind) {
        if (!target->array_kind)
            return strcmp(target->name, "Ljava/lang/Cloneable;") == 0 || strcmp(target->name, "Ljava/io/Serializable;") == 0;
        if (k->array_kind != target->array_kind)
            return 0;
        if (!k->component || !target->component)
            return k->component == target->component;
        return vm_instance_of(k->component, target->component);
    }
    if (!(target->access & ACC_INTERFACE)) { /* a class can only be reached through super */
        for (Class *c = k; c; c = c->super)
            if (c == target)
                return 1;
        return 0;
    }
    for (Class *c = k; c; c = c->super) {
        if (c == target)
            return 1;
        for (uint16_t i = 0; i < c->ninterfaces; i++)
            if (vm_instance_of(c->interfaces[i], target))
                return 1;
    }
    return 0;
}

/* ---- loading ---- */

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

static int field_words(char type) { return type == 'J' || type == 'D' ? 2 : 1; }

static Class *load_class(VM *vm, const char *name, Dex *dex, const uint8_t *def)
{
    Class *c = calloc(1, sizeof *c);
    c->name = name;
    c->dex = dex;
    c->class_def = def;
    c->access = rd32(def + 4);
    uint32_t super_idx = rd32(def + 8);
    if (super_idx != 0xffffffffu && vm_class_name(vm, dex_type(dex, super_idx)) != name) {
        c->super = vm_find_class(vm, dex_type(dex, super_idx));
        if (!c->super) {
            fprintf(stderr, "henge-vm: %s: missing superclass %s\n", name, dex_type(dex, super_idx));
            free(c);
            return NULL;
        }
    }
    uint32_t if_off = rd32(def + 12);
    if (if_off) {
        const uint8_t *tl = dex->data + if_off;
        c->ninterfaces = (uint16_t)rd32(tl);
        c->interfaces = calloc(c->ninterfaces ? c->ninterfaces : 1, sizeof *c->interfaces);
        for (uint16_t i = 0; i < c->ninterfaces; i++) {
            c->interfaces[i] = vm_find_class(vm, dex_type(dex, rd16(tl + 4 + i * 2)));
            if (!c->interfaces[i]) {
                fprintf(stderr, "henge-vm: %s: missing interface %s\n", name, dex_type(dex, rd16(tl + 4 + i * 2)));
                free(c->interfaces);
                free(c);
                return NULL;
            }
        }
    }
    uint32_t sv_off = rd32(def + 28);
    c->static_values = sv_off ? dex->data + sv_off : NULL;

    uint32_t data_off = rd32(def + 24);
    uint32_t nstatic = 0, ninst = 0, ndirect = 0, nvirtual = 0;
    const uint8_t *cd = data_off ? dex->data + data_off : NULL;
    const uint8_t *p = cd;
    if (cd) {
        nstatic = dex_uleb(&p);
        ninst = dex_uleb(&p);
        ndirect = dex_uleb(&p);
        nvirtual = dex_uleb(&p);
    }

    /* fields: statics first (in the order static values are encoded), then instance fields */
    c->nfields = (uint16_t)(nstatic + ninst);
    c->ninstance = (uint16_t)ninst;
    c->fields = calloc(c->nfields ? c->nfields : 1, sizeof *c->fields);
    uint32_t inst_base = c->super ? c->super->inst_words : 0, inst_words = inst_base, static_words = 0;
    uint32_t idx = 0;
    for (uint32_t i = 0; i < nstatic + ninst; i++) {
        if (i == nstatic) idx = 0;
        idx += dex_uleb(&p);
        uint32_t access = dex_uleb(&p);
        const uint8_t *fid = dex->field_ids + idx * 8;
        Field *f = &c->fields[i];
        f->cls = c;
        f->name = dex_string(dex, rd32(fid + 4));
        f->type_desc = dex_type(dex, rd16(fid + 2));
        f->type = f->type_desc[0];
        f->access = access;
        if (i < nstatic) {
            f->access |= ACC_STATIC;
            f->offset = static_words;
            static_words += (uint32_t)field_words(f->type);
        } else {
            f->offset = inst_words;
            inst_words += (uint32_t)field_words(f->type);
        }
    }
    c->inst_words = inst_words;
    c->static_words = static_words;
    c->statics = calloc(static_words ? static_words : 1, 4);
    uint16_t nref = c->super ? c->super->nref : 0;
    for (uint32_t i = nstatic; i < nstatic + ninst; i++)
        if (c->fields[i].type == 'L' || c->fields[i].type == '[') nref++;
    c->ref_offsets = calloc(nref ? nref : 1, sizeof *c->ref_offsets);
    c->nref = 0;
    if (c->super)
        for (uint16_t i = 0; i < c->super->nref; i++) c->ref_offsets[c->nref++] = c->super->ref_offsets[i];
    for (uint32_t i = nstatic; i < nstatic + ninst; i++)
        if (c->fields[i].type == 'L' || c->fields[i].type == '[') c->ref_offsets[c->nref++] = c->fields[i].offset;

    /* methods */
    c->nmethods = (uint16_t)(ndirect + nvirtual);
    c->methods = calloc(c->nmethods ? c->nmethods : 1, sizeof *c->methods);
    idx = 0;
    for (uint32_t i = 0; i < ndirect + nvirtual; i++) {
        if (i == ndirect) idx = 0;
        idx += dex_uleb(&p);
        uint32_t access = dex_uleb(&p);
        uint32_t code_off = dex_uleb(&p);
        const uint8_t *mid = dex->method_ids + idx * 8;
        Method *m = &c->methods[i];
        m->cls = c;
        m->dex = dex;
        m->name = dex_string(dex, rd32(mid + 4));
        m->sig = vm_dex_signature(vm, dex, idx);
        m->shorty = dex_string(dex, rd32(dex->proto_ids + rd16(mid + 2) * 12));
        m->access = access;
        m->arg_words = vm_sig_arg_words(m->sig, (access & ACC_STATIC) != 0);
        if (code_off) {
            const uint8_t *code = dex->data + code_off;
            m->registers = rd16(code);
            m->ins = rd16(code + 2);
            m->outs = rd16(code + 4);
            m->tries = rd16(code + 6);
            m->insns_size = rd32(code + 12);
            m->insns = (const uint16_t *)(code + 16);
            if (m->tries)
                m->tries_data = code + 16 + (size_t)m->insns_size * 2 + ((m->insns_size & 1) ? 2 : 0);
        }
        if ((access & ACC_NATIVE) || (access & ACC_CONSTRUCTOR))
            m->native = vm_find_native(vm, name, m->sig);
    }
    build_vtable(c);
    c->state = 1;

    struct class_entry *e = index_find(vm, name, 1);
    e->cls = c;
    add_class(vm, c);
    return c;
}

/* ---- initialization ---- */

static void apply_static_values(Thread *t, Class *c)
{
    if (!c->static_values)
        return;
    const uint8_t *p = c->static_values;
    uint32_t n = dex_uleb(&p);
    uint32_t nstatic = (uint32_t)(c->nfields - c->ninstance);
    for (uint32_t i = 0; i < n && i < nstatic; i++) {
        Field *f = &c->fields[i];
        uint8_t hdr = *p++;
        uint32_t type = hdr & 0x1f, arg = hdr >> 5, size = arg + 1;
        uint64_t v = 0;
        if (type == 0x1e) { /* null */
            continue;
        } else if (type == 0x1f) { /* boolean */
            v = arg;
        } else {
            for (uint32_t k = 0; k < size; k++) v |= (uint64_t)p[k] << (8 * k);
            p += size;
            if (type == 0x00 || type == 0x02 || type == 0x04 || type == 0x06) { /* sign-extend */
                uint32_t bits = 8 * size;
                if (bits < 64 && (v >> (bits - 1)) & 1) v |= ~0ull << bits;
            } else if (type == 0x10) { /* float: zero-extended to the right */
                v <<= 8 * (4 - size);
            } else if (type == 0x11) {
                v <<= 8 * (8 - size);
            } else if (type == 0x17) { /* string */
                Dex *d = c->dex;
                if (!d->res_strings[v]) {
                    Ref s = vm_new_string_utf8(t, dex_string(d, (uint32_t)v));
                    d->res_strings[v] = vm_intern_string(t, s);
                }
                v = d->res_strings[v];
            } else {
                return; /* arrays, annotations, types: not expected as constants */
            }
        }
        if (field_words(f->type) == 2) {
            c->statics[f->offset] = (uint32_t)v;
            c->statics[f->offset + 1] = (uint32_t)(v >> 32);
        } else {
            c->statics[f->offset] = (uint32_t)v;
        }
    }
}

int vm_init_class(Thread *t, Class *c)
{
    if (c->state >= 3) {
        if (c->state == 4) {
            vm_throw(t, "Ljava/lang/NoClassDefFoundError;", c->name);
            return -1;
        }
        return 0;
    }
    if (c->state == 2)
        return 0; /* being initialized on this thread (the global lock keeps others out) */
    c->state = 2;
    if (c->super && vm_init_class(t, c->super) != 0) {
        c->state = 4;
        return -1;
    }
    apply_static_values(t, c);
    Method *clinit = find_declared(c, vm_intern(t->vm, "<clinit>()V"));
    if (clinit) {
        vm_invoke(t, clinit, NULL);
        if (t->exception) {
            c->state = 4;
            return -1;
        }
    }
    c->state = 3;
    return 0;
}

Ref vm_class_object(Thread *t, Class *c)
{
    if (c->class_obj)
        return c->class_obj;
    Ref r = vm_new_object(t, t->vm->cls_class);
    Object *o = vm_obj(t->vm, r);
    uint64_t p = (uint64_t)(uintptr_t)c; /* Class.handle is the first (long) field */
    o->u.words[0] = (uint32_t)p;
    o->u.words[1] = (uint32_t)(p >> 32);
    c->class_obj = r;
    return r;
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
    c->state = 3;
    vm->primitives[(unsigned char)desc] = c;
    add_class(vm, c);
    return c;
}
