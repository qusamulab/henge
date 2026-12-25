/* java.lang.Object, System and java.io.PrintStream, and the registration of all core natives. */
#include "natives.h"
#include "../threads.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

/* ---- Object ---- */

NATIVE(object_get_class) { UNUSED; return vm_class_object(t, obj(t, a[0])->cls); }

/* Identity hash. Strings keep their content hash in Object.hash, so theirs is derived from the handle
 * each time instead of being stored. */
static uint32_t identity_hash(Object *o, Ref r)
{
    uint32_t h = (r * 0x9E3779B1u >> 1) | 1;
    if (o->kind == OBJ_STRING) return h;
    if (!o->hash) o->hash = h;
    return o->hash;
}

NATIVE(object_hash_code)
{
    Object *o = obj(t, a[0]);
    return o->kind == OBJ_STRING ? vm_string_hash(o) : identity_hash(o, a[0]);
}

NATIVE(object_clone)
{
    Object *o = obj(t, a[0]);
    if (o->kind == OBJ_ARRAY) {
        Ref r = vm_new_array(t, o->cls, o->length);
        if (t->exception) return 0;
        Object *n = obj(t, r);
        o = obj(t, a[0]); /* the table may have moved nothing, but be safe */
        memcpy(n->u.bytes, o->u.bytes, (size_t)o->length * vm_elem_size(o->cls->array_kind));
        return r;
    }
    Class *cl = vm_find_class(t->vm, "Ljava/lang/Cloneable;");
    if (!cl || !vm_instance_of(o->cls, cl)) {
        vm_throw(t, "Ljava/lang/CloneNotSupportedException;", o->cls->name);
        return 0;
    }
    Ref r = vm_new_object(t, o->cls);
    o = obj(t, a[0]);
    memcpy(obj(t, r)->u.words, o->u.words, (size_t)o->cls->inst_words * 4);
    return r;
}

NATIVE(object_init) { UNUSED; return 0; }
NATIVE(object_notify) { vm_monitor_notify(t, a[0], 0); return 0; }
NATIVE(object_notify_all) { vm_monitor_notify(t, a[0], 1); return 0; }
NATIVE(object_wait) { vm_monitor_wait(t, a[0], (int64_t)vm_wide(&a[1])); return 0; }

/* ---- System ---- */

NATIVE(system_arraycopy)
{
    if (!a[0] || !a[2]) return npe(t);
    Object *s = obj(t, a[0]), *d = obj(t, a[2]);
    int32_t sp = (int32_t)a[1], dp = (int32_t)a[3], n = (int32_t)a[4];
    if (s->kind != OBJ_ARRAY || d->kind != OBJ_ARRAY) { vm_throw(t, "Ljava/lang/ArrayStoreException;", "not an array"); return 0; }
    if (s->cls->array_kind != d->cls->array_kind) { vm_throw(t, "Ljava/lang/ArrayStoreException;", "type mismatch"); return 0; }
    if (sp < 0 || dp < 0 || n < 0 || (uint32_t)(sp + n) > s->length || (uint32_t)(dp + n) > d->length) {
        vm_throw(t, "Ljava/lang/ArrayIndexOutOfBoundsException;", "arraycopy");
        return 0;
    }
    size_t es = vm_elem_size(s->cls->array_kind);
    memmove(d->u.bytes + (size_t)dp * es, s->u.bytes + (size_t)sp * es, (size_t)n * es);
    return 0;
}

NATIVE(system_millis) { UNUSED; struct timeval tv; gettimeofday(&tv, NULL); return (uint64_t)tv.tv_sec * 1000 + (uint64_t)tv.tv_usec / 1000; }
NATIVE(system_nanos) { UNUSED; struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec; }
NATIVE(system_identity_hash) { if (!a[0]) return 0; return identity_hash(obj(t, a[0]), a[0]); }
NATIVE(system_exit) { UNUSED; exit((int)a[0]); }
NATIVE(system_gc) { (void)a; vm_gc(t); return 0; }
NATIVE(system_load_library)
{
    if (!a[0]) { vm_throw(t, "Ljava/lang/NullPointerException;", "library name"); return 0; }
    char *name = vm_string_utf8(t->vm, a[0]);
    vm_jni_load(t, name);
    free(name);
    return 0;
}

/* ---- PrintStream ---- */

NATIVE(print_write)
{
    if (!a[1]) return npe(t);
    char *u = vm_string_utf8(t->vm, a[1]);
    FILE *f = a[0] == 2 ? stderr : stdout;
    fputs(u, f);
    fflush(f);
    free(u);
    return 0;
}

void vm_register_core_natives(VM *vm)
{
    R("Ljava/lang/Object;", "<init>", "()V", object_init);
    R("Ljava/lang/Object;", "getClass", "()Ljava/lang/Class;", object_get_class);
    R("Ljava/lang/Object;", "hashCode", "()I", object_hash_code);
    R("Ljava/lang/Object;", "clone", "()Ljava/lang/Object;", object_clone);
    R("Ljava/lang/Object;", "notify", "()V", object_notify);
    R("Ljava/lang/Object;", "notifyAll", "()V", object_notify_all);
    R("Ljava/lang/Object;", "wait", "(J)V", object_wait);
    R("Ljava/lang/System;", "arraycopy", "(Ljava/lang/Object;ILjava/lang/Object;II)V", system_arraycopy);
    R("Ljava/lang/System;", "currentTimeMillis", "()J", system_millis);
    R("Ljava/lang/System;", "nanoTime", "()J", system_nanos);
    R("Ljava/lang/System;", "identityHashCode", "(Ljava/lang/Object;)I", system_identity_hash);
    R("Ljava/lang/System;", "exit", "(I)V", system_exit);
    R("Ljava/lang/System;", "gc", "()V", system_gc);
    R("Ljava/lang/System;", "loadLibrary", "(Ljava/lang/String;)V", system_load_library);
    R("Ljava/lang/System;", "load", "(Ljava/lang/String;)V", system_load_library);
    R("Ljava/io/PrintStream;", "write", "(ILjava/lang/String;)V", print_write);

    vm_register_class_natives(vm);
    vm_register_thread_natives(vm);
    vm_register_string_natives(vm);
    vm_register_format_natives(vm);
    vm_register_number_natives(vm);
    vm_register_buffer_natives(vm);
    vm_register_reflect_natives(vm);
}
