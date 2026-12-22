/* What JNI code holds on to: object references, local frames, and string / array contents. */
#include "jni_internal.h"

#include <stdlib.h>
#include <string.h>

/* ---- references: generation-tagged tokens; everything but weak ones is pinned ---- */

static size_t pin(VM *vm, Ref r)
{
    for (size_t i = 0; i < vm->npins; i++) if (!vm->pins[i]) { vm->pins[i] = r; return i; }
    size_t i = vm->npins;
    vm_pin(vm, r);
    return i;
}
struct reference *jni_ref_cell(Thread *t, jobject object)
{
    if (!object) return NULL;
    uintptr_t token = (uintptr_t)object;
    size_t i = (uint32_t)token;
    struct jni_state *s = jni_state(t->vm);
    if (!i || i > s->nrefs) jni_fatal("invalid object reference");
    struct reference *r = &s->refs[i - 1];
    if (r->kind == JNIInvalidRefType || r->generation != token >> 32 ||
        (r->kind == JNILocalRefType && r->owner != t)) jni_fatal("stale or foreign local reference");
    return r;
}
Ref jni_ref(Thread *t, jobject object) { struct reference *r = jni_ref_cell(t, object); return r ? r->ref : 0; }
jobject jni_new_ref(Thread *t, Ref object, jobjectRefType kind)
{
    if (!object) return NULL;
    struct jni_state *s = jni_state(t->vm);
    size_t i = 0;
    while (i < s->nrefs && s->refs[i].kind != JNIInvalidRefType) i++;
    if (i == s->cap) {
        size_t cap = s->cap ? s->cap * 2 : 64;
        struct reference *next = realloc(s->refs, cap * sizeof *next);
        if (!next) { vm_throw(t, "Ljava/lang/OutOfMemoryError;", "JNI references"); return NULL; }
        memset(next + s->cap, 0, (cap - s->cap) * sizeof *next);
        s->refs = next; s->cap = cap;
    }
    if (i == s->nrefs) s->nrefs++;
    struct reference *r = &s->refs[i];
    if (!++r->generation) ++r->generation;
    r->kind = kind; r->ref = object; r->owner = t;
    r->serial = ++((struct local_env *)t->jni_env)->serial;
    r->pin = kind == JNIWeakGlobalRefType ? SIZE_MAX : pin(t->vm, object);
    return (jobject)(uintptr_t)(((uint64_t)r->generation << 32) | (i + 1));
}
jobject jni_local(Thread *t, Ref object) { return jni_new_ref(t, object, JNILocalRefType); }
void jni_delete_ref(Thread *t, jobject object, jobjectRefType kind)
{
    struct reference *r = jni_ref_cell(t, object);
    if (!r) return;
    if (r->kind != kind) jni_fatal("wrong Delete*Ref function");
    if (r->pin != SIZE_MAX) t->vm->pins[r->pin] = 0;
    r->kind = JNIInvalidRefType;
}
void vm_jni_sweep_weak(VM *vm)
{
    struct jni_state *s = jni_state(vm); if (!s) return;
    for (size_t i = 0; i < s->nrefs; i++) if (s->refs[i].kind == JNIWeakGlobalRefType) {
        Object *o = vm_obj(vm, s->refs[i].ref);
        if (!o || !o->mark) s->refs[i].ref = 0;
    }
}

/* ---- local frames ---- */

jint jni_push_frame(Thread *t, jint capacity)
{
    struct local_env *e = t->jni_env;
    if (capacity < 0 || e->nframes == 128) { vm_throw(t, "Ljava/lang/OutOfMemoryError;", "JNI local frame"); return JNI_ERR; }
    e->frames[e->nframes++] = e->serial;
    return JNI_OK;
}
void jni_drop_locals(Thread *t, uint64_t mark)
{
    struct jni_state *s = jni_state(t->vm);
    for (size_t i = 0; i < s->nrefs; i++) {
        struct reference *r = &s->refs[i];
        if (r->kind == JNILocalRefType && r->owner == t && r->serial > mark) {
            t->vm->pins[r->pin] = 0; r->kind = JNIInvalidRefType;
        }
    }
}
Ref jni_pop_frame(Thread *t, Ref result)
{
    struct local_env *e = t->jni_env;
    if (!e->nframes) jni_fatal("PopLocalFrame without PushLocalFrame");
    uint64_t mark = e->frames[--e->nframes];
    jni_drop_locals(t, mark);
    return result;
}

/* ---- leases: string and array contents handed to native code, pinned until released ---- */

struct lease *jni_lease(Thread *t, Ref r, const void *ptr, void *allocated)
{
    struct lease *l = malloc(sizeof *l);
    if (!l) { free(allocated); vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL); return NULL; }
    *l = (struct lease){ptr, allocated, r, pin(t->vm, r), jni_state(t->vm)->leases};
    jni_state(t->vm)->leases = l;
    return l;
}
void jni_release(Thread *t, Ref r, const void *ptr, int keep)
{
    struct lease **link = &jni_state(t->vm)->leases;
    while (*link && ((*link)->ptr != ptr || (*link)->ref != r)) link = &(*link)->next;
    if (!*link) jni_fatal("release of unacquired string/array contents");
    if (keep) return;
    struct lease *l = *link; *link = l->next;
    t->vm->pins[l->pin] = 0; free(l->allocated); free(l);
}
