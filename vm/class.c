/* Type and member resolution, virtual dispatch and class initialization. class_load.c builds the classes. */
#include "dex/descriptors.h"
#include "dex/dex_read.h"
#include "threads.h"

#include <stdio.h>
#include <string.h>

/* ---- resolution ---- */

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
        if (vm_type_words(f->type) == 2) {
            c->statics[f->offset] = (uint32_t)v;
            c->statics[f->offset + 1] = (uint32_t)(v >> 32);
        } else {
            c->statics[f->offset] = (uint32_t)v;
        }
    }
}

static int run_initializer(Thread *t, Class *c)
{
    if (c->super && vm_init_class(t, c->super) != 0)
        return -1;
    apply_static_values(t, c);
    Method *clinit = find_declared(c, vm_intern(t->vm, "<clinit>()V"));
    if (clinit)
        vm_invoke(t, clinit, NULL);
    return t->exception ? -1 : 0;
}

int vm_init_class(Thread *t, Class *c)
{
    if (c->state >= CLASS_INITIALIZED) {
        if (c->state == CLASS_ERROR) {
            vm_throw(t, "Ljava/lang/NoClassDefFoundError;", c->name);
            return -1;
        }
        return 0;
    }
    if (c->state == CLASS_INITIALIZING) {
        if (c->init_thread == t)
            return 0; /* a use from within its own <clinit> */
        vm_await_class(t, c);
        if (vm_thread_stopping(t)) { t->exception = t->vm->stop_error; return -1; }
        return vm_init_class(t, c);
    }
    c->state = CLASS_INITIALIZING;
    c->init_thread = t;
    int ok = run_initializer(t, c) == 0;
    c->state = ok ? CLASS_INITIALIZED : CLASS_ERROR;
    c->init_thread = NULL;
    vm_class_ready(t->vm);
    return ok ? 0 : -1;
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
