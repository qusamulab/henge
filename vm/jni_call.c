/* VM to native: loading JNI libraries, finding Java_* exports and calling native methods. */
#include "jni_internal.h"
#include "henge/henge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct call_frame { uint64_t gp[8], fp[8], stack[256]; size_t nstack; };
extern uint64_t vm_jni_call(void *function, struct call_frame *frame, int return_type);
static void call_arg(struct call_frame *f, uint64_t value, int fp, unsigned *gp_count, unsigned *fp_count)
{
    unsigned *n = fp ? fp_count : gp_count;
    if (*n < 8) (fp ? f->fp : f->gp)[(*n)++] = value;
    else { if (f->nstack == 256) jni_fatal("native signature exceeds bridge capacity"); f->stack[f->nstack++] = value; }
}
static void jni_name(char *out, size_t cap, const char *text, int descriptor)
{
    size_t n = strlen(out);
    for (const unsigned char *p = (const unsigned char *)text; *p && n + 8 < cap; p++) {
        if (descriptor && (*p == '(' || *p == ')')) { if (*p == ')') break; continue; }
        if (*p == '/' || *p == '.') out[n++] = '_';
        else if (*p == '_') { out[n++] = '_'; out[n++] = '1'; }
        else if (*p == ';') { out[n++] = '_'; out[n++] = '2'; }
        else if (*p == '[') { out[n++] = '_'; out[n++] = '3'; }
        else if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9')) out[n++] = (char)*p;
        else {
            unsigned c = *p;
            if ((c & 0xe0) == 0xc0 && p[1]) { c = ((c & 31) << 6) | (p[1] & 63); p++; }
            else if ((c & 0xf0) == 0xe0 && p[1] && p[2]) { c = ((c & 15) << 12) | ((p[1] & 63) << 6) | (p[2] & 63); p += 2; }
            n += (size_t)snprintf(out + n, cap - n, "_0%04x", c);
        }
    }
    out[n] = 0;
}
static void *find_export(Thread *t, const char *name)
{
    for (struct loaded_library *l = jni_state(t->vm)->libraries; l; l = l->next) {
        if (l->status == LIBRARY_FAILED || (l->status == LIBRARY_LOADING && l->owner != t)) continue;
        void *p = henge_dlsym(l->image, name);
        if (p) return p;
    }
    return NULL;
}
/* The Java_* export for m: the short name, then the one with its parameters. */
static void *find_native(Thread *t, Method *m)
{
    char name[2048] = "Java_", cls[1024];
    snprintf(cls, sizeof cls, "%.*s", (int)strlen(m->cls->name) - 2, m->cls->name + 1);
    jni_name(name, sizeof name, cls, 0);
    strcat(name, "_"); jni_name(name, sizeof name, m->name, 0);
    void *p = find_export(t, name);
    if (p) return p;
    strcat(name, "__"); jni_name(name, sizeof name, strchr(m->sig, '('), 1);
    return find_export(t, name);
}
/* Register bits of a value a native method returned (narrow types leave the upper bits undefined). */
static uint64_t native_result(Thread *t, uint64_t bits, char type)
{
    switch (type) {
    case 'L': case '[': return jni_ref(t, (jobject)(uintptr_t)bits);
    case 'Z': return (uint8_t)bits;
    case 'B': return (uint32_t)(int8_t)bits;
    case 'S': return (uint32_t)(int16_t)bits;
    case 'C': return (uint16_t)bits;
    case 'I': case 'F': return (uint32_t)bits;
    default: return bits;
    }
}
uint64_t vm_jni_invoke(Thread *t, Method *m, uint32_t *args)
{
    if (!m->jni_native) m->jni_native = find_native(t, m);
    if (!m->jni_native) { vm_throw(t, "Ljava/lang/UnsatisfiedLinkError;", m->sig); return 0; }
    JNIEnv *env = vm_jni_env(t);
    if (jni_push_frame(t, m->arg_words + 16)) return 0;
    struct call_frame f = {0}; unsigned ng = 0, nf = 0; size_t w = 0;
    call_arg(&f, (uintptr_t)env, 0, &ng, &nf);
    Ref self = (m->access & ACC_STATIC) ? vm_class_object(t, m->cls) : args[w++];
    call_arg(&f, (uintptr_t)jni_local(t, self), 0, &ng, &nf);
    for (const char *p = strchr(m->sig, '(') + 1; *p != ')'; p = descriptor_next(p)) {
        char type = *p;
        uint64_t bits = args[w++];
        if (type == 'J' || type == 'D') bits |= (uint64_t)args[w++] << 32;
        if (type == 'L' || type == '[') bits = (uintptr_t)jni_local(t, (Ref)bits);
        call_arg(&f, bits, type == 'F' || type == 'D', &ng, &nf);
    }
    char result_type = strchr(m->sig, ')')[1];
    unsigned depth = vm_suspend(t);
    uint64_t result = vm_jni_call(m->jni_native, &f, result_type);
    vm_resume(t, depth);
    result = native_result(t, result, result_type);
    jni_pop_frame(t, (Ref)result);
    return t->exception ? 0 : result;
}

/* ---- System.loadLibrary ---- */

/* Returns -1 if JNI_OnLoad could not be called; what it threw stays pending. */
static int run_onload(Thread *t, struct loaded_library *l)
{
    jint (*onload)(JavaVM *, void *) = (void *)henge_dlsym(l->image, "JNI_OnLoad");
    if (!onload) return 0;
    struct local_env *env = vm_jni_env(t);
    if (jni_push_frame(t, 16) != JNI_OK) return -1;
    struct loaded_library *previous = env->loading; env->loading = l;
    unsigned depth = vm_suspend(t);
    jint version = onload(vm_java_vm(t->vm), NULL);
    vm_resume(t, depth);
    env->loading = previous;
    jni_pop_frame(t, 0);
    if (!t->exception && !jni_version_supported(version))
        vm_throw(t, "Ljava/lang/UnsatisfiedLinkError;", "JNI_OnLoad returned an unsupported version");
    return 0;
}
/* Keeps the natives JNI_OnLoad registered, or restores the previous ones if it failed. */
static void settle_registrations(struct loaded_library *l)
{
    while (l->registrations) {
        struct registration *r = l->registrations; l->registrations = r->next;
        if (l->status == LIBRARY_FAILED) r->method->jni_native = r->previous;
        free(r);
    }
}
int vm_jni_load(Thread *t, const char *name)
{
    char library[1024], err[512];
    if (!name || !*name) { vm_throw(t, "Ljava/lang/UnsatisfiedLinkError;", "empty library name"); return -1; }
    if (strchr(name, '/')) snprintf(library, sizeof library, "%s", name);
    else snprintf(library, sizeof library, "lib%s.so", name);
    unsigned depth = vm_suspend(t);
    henge_image *image = henge_load(library, err, sizeof err);
    vm_resume(t, depth);
    if (!image) { vm_throw(t, "Ljava/lang/UnsatisfiedLinkError;", err); return -1; }
    struct jni_state *s = jni_state(t->vm);
    for (struct loaded_library *l = s->libraries; l; l = l->next) if (l->image == image) {
        if (l->status == LIBRARY_READY || (l->status == LIBRARY_LOADING && l->owner == t)) return 0;
        vm_throw(t, "Ljava/lang/UnsatisfiedLinkError;", l->status == LIBRARY_FAILED ? "previous JNI_OnLoad failed" : "JNI_OnLoad is in progress on another thread");
        return -1;
    }
    struct loaded_library *l = calloc(1, sizeof *l);
    if (!l) { vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL); return -1; }
    l->image = image; l->next = s->libraries; l->owner = t; s->libraries = l;
    if (run_onload(t, l) != 0) { l->status = LIBRARY_FAILED; return -1; }
    l->status = t->exception ? LIBRARY_FAILED : LIBRARY_READY;
    settle_registrations(l);
    return t->exception ? -1 : 0;
}

int vm_jni_has_libraries(VM *vm) { return jni_state(vm) && jni_state(vm)->libraries != NULL; }
