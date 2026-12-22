/* Object, Class, reflection, threads, System and PrintStream. */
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

/* ---- Thread ---- */

NATIVE(thread_sleep) { vm_sleep(t, (int64_t)vm_wide(a)); return 0; }
NATIVE(thread_start) { return vm_start_java_thread(t, a[0]) == 0; }
NATIVE(thread_yield) { (void)a; vm_resume(t, vm_suspend(t)); return 0; }

/* The Thread object of the VM's first thread or of an attached native thread is made on demand. */
static Ref thread_object(Thread *t, Thread *of)
{
    if (!of->thread_obj)
        of->thread_obj = (Ref)vm_call_static(t, "Ljava/lang/Thread;", "henge_attach", "(Z)Ljava/lang/Thread;", (uint32_t[]){of == t->vm->main_thread});
    return of->thread_obj;
}
NATIVE(thread_current) { (void)a; return thread_object(t, t); }
NATIVE(thread_main) { (void)a; return thread_object(t, t->vm->main_thread); }
NATIVE(thread_interrupt) { vm_interrupt(t->vm, a[0]); return 0; }
NATIVE(thread_is_interrupted) { return (uint64_t)vm_is_interrupted(t->vm, a[0]); }
NATIVE(thread_interrupted) { (void)a; int was = t->interrupted; t->interrupted = 0; return (uint64_t)was; }
NATIVE(thread_holds_lock) { if (!a[0]) return (uint64_t)npe(t); return obj(t, a[0])->lock_owner == t->id; }

NATIVE(thread_uncaught)
{
    char *message = vm_string_utf8(t->vm, a[0]);
    if (vm_android_log) vm_android_log(6, "AndroidRuntime", message);
    else fprintf(stderr, "%s\n", message);
    free(message);
    return 0;
}

/* ---- Class ---- */

static Class *mirror_class(Thread *t, Ref r)
{
    Object *o = obj(t, r);
    uint64_t p = (uint64_t)o->u.words[0] | (uint64_t)o->u.words[1] << 32;
    return (Class *)(uintptr_t)p;
}

static const char *primitive_name(char d)
{
    switch (d) {
    case 'I': return "int"; case 'J': return "long"; case 'S': return "short"; case 'B': return "byte";
    case 'C': return "char"; case 'Z': return "boolean"; case 'F': return "float"; case 'D': return "double";
    default: return "void";
    }
}

NATIVE(class_get_name)
{
    Class *c = mirror_class(t, a[0]);
    char buf[512];
    const char *n = c->name;
    if (n[1] == 0) {
        snprintf(buf, sizeof buf, "%s", primitive_name(n[0]));
    } else if (n[0] == 'L') {
        snprintf(buf, sizeof buf, "%s", n + 1);
        buf[strlen(buf) - 1] = 0;
    } else {
        snprintf(buf, sizeof buf, "%s", n);
    }
    for (char *p = buf; *p; p++) if (*p == '/') *p = '.';
    return vm_new_string_utf8(t, buf);
}

NATIVE(class_is_instance)
{
    if (!a[1]) return 0;
    return vm_instance_of(obj(t, a[1])->cls, mirror_class(t, a[0]));
}

NATIVE(class_is_array) { return mirror_class(t, a[0])->array_kind != 0; }
NATIVE(class_is_interface) { return (mirror_class(t, a[0])->access & ACC_INTERFACE) != 0; }

NATIVE(class_get_superclass)
{
    Class *s = mirror_class(t, a[0])->super;
    return s ? vm_class_object(t, s) : 0;
}

NATIVE(class_get_component_type)
{
    Class *c = mirror_class(t, a[0]);
    return c->component ? vm_class_object(t, c->component) : 0;
}

NATIVE(class_enum_constants)
{
    Class *c = mirror_class(t, a[0]);
    char proto[600];
    snprintf(proto, sizeof proto, "()[%s", c->name);
    Method *m = vm_find_method(c, "values", proto);
    if (!m || !(m->access & ACC_STATIC)) return 0;
    if (vm_init_class(t, c) != 0) return 0;
    return vm_invoke(t, m, NULL);
}

NATIVE(class_hash_code) { (void)t; return a[0] * 0x9E3779B1u >> 1; }

NATIVE(class_for_name)
{
    if (!a[0]) { npe(t); return 0; }
    char *n = vm_string_utf8(t->vm, a[0]);
    char desc[512];
    for (char *p = n; *p; p++) if (*p == '.') *p = '/';
    if (n[0] == '[') snprintf(desc, sizeof desc, "%s", n);
    else snprintf(desc, sizeof desc, "L%s;", n);
    Class *c = vm_find_class(t->vm, desc);
    if (!c) {
        vm_throw(t, "Ljava/lang/ClassNotFoundException;", n);
        free(n);
        return 0;
    }
    free(n);
    return vm_class_object(t, c);
}

NATIVE(class_get_primitive)
{
    char *n = vm_string_utf8(t->vm, a[0]);
    char d = !strcmp(n, "int") ? 'I' : !strcmp(n, "long") ? 'J' : !strcmp(n, "short") ? 'S' : !strcmp(n, "byte") ? 'B' :
             !strcmp(n, "char") ? 'C' : !strcmp(n, "boolean") ? 'Z' : !strcmp(n, "float") ? 'F' : !strcmp(n, "double") ? 'D' : 'V';
    free(n);
    return vm_class_object(t, vm_primitive_class(t->vm, d));
}

/* ---- java.lang.reflect.Array ---- */

static Ref make_multi(Thread *t, Class *array_cls, const uint32_t *dims, uint32_t ndims)
{
    if ((int32_t)dims[0] < 0) {
        vm_throw(t, "Ljava/lang/NegativeArraySizeException;", NULL);
        return 0;
    }
    Ref r = vm_new_array(t, array_cls, dims[0]);
    if (t->exception || ndims == 1)
        return r;
    for (uint32_t i = 0; i < dims[0]; i++) {
        Ref sub = make_multi(t, array_cls->component, dims + 1, ndims - 1);
        if (t->exception) return 0;
        ((uint32_t *)vm_obj(t->vm, r)->u.bytes)[i] = sub;
    }
    return r;
}

static uint64_t new_array_dims(Thread *t, Ref component, const uint32_t *dims, uint32_t ndims)
{
    Class *c = mirror_class(t, component);
    char desc[512];
    uint32_t k = 0;
    for (uint32_t i = 0; i < ndims; i++) desc[k++] = '[';
    snprintf(desc + k, sizeof desc - k, "%s", c->name);
    Class *ac = vm_find_class(t->vm, desc);
    if (!ac) { vm_throw(t, "Ljava/lang/NoClassDefFoundError;", desc); return 0; }
    return make_multi(t, ac, dims, ndims);
}

NATIVE(array_new_instance1) { uint32_t d[1] = {a[1]}; return new_array_dims(t, a[0], d, 1); }

NATIVE(array_new_instance_n)
{
    if (!a[1]) return npe(t);
    Object *dims = obj(t, a[1]);
    if (dims->length == 0) { vm_throw(t, "Ljava/lang/IllegalArgumentException;", "no dimensions"); return 0; }
    uint32_t copy[16];
    uint32_t n = dims->length > 16 ? 16 : dims->length;
    memcpy(copy, dims->u.bytes, (size_t)n * 4);
    return new_array_dims(t, a[0], copy, n);
}

NATIVE(array_get_length)
{
    if (!a[0]) return npe(t);
    return obj(t, a[0])->length;
}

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

void (*vm_log_sink)(int fd, const char *text);

NATIVE(print_write)
{
    if (!a[1]) return npe(t);
    char *u = vm_string_utf8(t->vm, a[1]);
    if (vm_log_sink) {
        vm_log_sink((int)a[0], u);
    } else {
        FILE *f = a[0] == 2 ? stderr : stdout;
        fputs(u, f);
        fflush(f);
    }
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
    R("Ljava/lang/Class;", "getName", "()Ljava/lang/String;", class_get_name);
    R("Ljava/lang/Class;", "isInstance", "(Ljava/lang/Object;)Z", class_is_instance);
    R("Ljava/lang/Class;", "isArray", "()Z", class_is_array);
    R("Ljava/lang/Class;", "isInterface", "()Z", class_is_interface);
    R("Ljava/lang/Class;", "getSuperclass", "()Ljava/lang/Class;", class_get_superclass);
    R("Ljava/lang/Class;", "getComponentType", "()Ljava/lang/Class;", class_get_component_type);
    R("Ljava/lang/Class;", "hashCode", "()I", class_hash_code);
    R("Ljava/lang/Class;", "getEnumConstants", "()[Ljava/lang/Object;", class_enum_constants);
#define T(name, proto, fn) R("Ljava/lang/Thread;", name, proto, fn)
    T("nSleep", "(J)V", thread_sleep); T("nStart", "()Z", thread_start); T("yield", "()V", thread_yield);
    T("currentThread", "()Ljava/lang/Thread;", thread_current); T("henge_mainThread", "()Ljava/lang/Thread;", thread_main);
    T("interrupt", "()V", thread_interrupt); T("isInterrupted", "()Z", thread_is_interrupted);
    T("interrupted", "()Z", thread_interrupted); T("holdsLock", "(Ljava/lang/Object;)Z", thread_holds_lock);
    T("nUncaught", "(Ljava/lang/String;)V", thread_uncaught);
#undef T
    R("Ljava/lang/Class;", "getPrimitiveClass", "(Ljava/lang/String;)Ljava/lang/Class;", class_get_primitive);
    R("Ljava/lang/reflect/Array;", "newInstance", "(Ljava/lang/Class;I)Ljava/lang/Object;", array_new_instance1);
    R("Ljava/lang/reflect/Array;", "newInstance", "(Ljava/lang/Class;[I)Ljava/lang/Object;", array_new_instance_n);
    R("Ljava/lang/reflect/Array;", "getLength", "(Ljava/lang/Object;)I", array_get_length);
    R("Ljava/lang/Class;", "forName", "(Ljava/lang/String;)Ljava/lang/Class;", class_for_name);
    vm_register_string_natives(vm);
    vm_register_number_natives(vm);
    vm_register_buffer_natives(vm);
    vm_register_reflect_natives(vm);
    R("Ljava/lang/System;", "arraycopy", "(Ljava/lang/Object;ILjava/lang/Object;II)V", system_arraycopy);
    R("Ljava/lang/System;", "currentTimeMillis", "()J", system_millis);
    R("Ljava/lang/System;", "nanoTime", "()J", system_nanos);
    R("Ljava/lang/System;", "identityHashCode", "(Ljava/lang/Object;)I", system_identity_hash);
    R("Ljava/lang/System;", "exit", "(I)V", system_exit);
    R("Ljava/lang/System;", "gc", "()V", system_gc);
    R("Ljava/lang/System;", "loadLibrary", "(Ljava/lang/String;)V", system_load_library);
    R("Ljava/lang/System;", "load", "(Ljava/lang/String;)V", system_load_library);
    R("Ljava/io/PrintStream;", "write", "(ILjava/lang/String;)V", print_write);
}
