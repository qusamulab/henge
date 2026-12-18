/* VM lifetime, thread ownership and host entry points. */
#include <stdatomic.h>
#include "vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The process-wide JNI binding and Android callbacks have a single owner. */
static atomic_flag active = ATOMIC_FLAG_INIT;

/* ---- exceptions ---- */

void vm_throw(Thread *t, const char *desc, const char *msg)
{
    VM *vm = t->vm;
    Class *c = vm_find_class(vm, desc);
    if (!c) {
        fprintf(stderr, "henge-vm: missing exception class %s (%s)\n", desc, msg ? msg : "");
        c = vm_find_class(vm, "Ljava/lang/RuntimeException;");
        if (!c)
            abort();
    }
    if (vm_init_class(t, c) != 0)
        return;
    Ref o = vm_new_object(t, c);
    vm_pin(vm, o); /* survives the constructor call below */
    Method *ctor = vm_find_method(c, "<init>", "(Ljava/lang/String;)V");
    if (ctor && msg) {
        uint32_t args[2] = {o, vm_new_string_utf8(t, msg)};
        vm_invoke(t, ctor, args);
    } else if ((ctor = vm_find_method(c, "<init>", "()V"))) {
        uint32_t args[1] = {o};
        vm_invoke(t, ctor, args);
    }
    vm->npins--; /* unpin */
    if (!t->exception) /* else the constructor's own exception wins */
        t->exception = o;
}

Thread *vm_main_thread(VM *vm) { return vm->main_thread; }

static Thread *new_thread(VM *vm)
{
    Thread *t = calloc(1, sizeof *t);
    t->vm = vm;
    t->stack = malloc((size_t)VM_STACK_WORDS * 4);
    t->sp = t->stack;
    t->stack_end = t->stack + VM_STACK_WORDS;
    t->pthread = pthread_self();
    t->next = vm->threads;
    vm->threads = t;
    return t;
}

Thread *vm_attach_thread(VM *vm)
{
    for (Thread *t = vm->threads; t; t = t->next)
        if (!t->jni_detached && pthread_equal(t->pthread, pthread_self())) return t;
    return new_thread(vm);
}

void vm_enter(Thread *t) { if (!t->lock_depth++) pthread_mutex_lock(&t->vm->lock); }
void vm_leave(Thread *t) { if (!--t->lock_depth) pthread_mutex_unlock(&t->vm->lock); }
unsigned vm_suspend(Thread *t)
{
    unsigned depth = t->lock_depth;
    t->lock_depth = 0;
    if (depth) pthread_mutex_unlock(&t->vm->lock);
    return depth;
}
void vm_resume(Thread *t, unsigned depth)
{
    if (depth) pthread_mutex_lock(&t->vm->lock);
    t->lock_depth = depth;
}

VM *vm_create(void)
{
    VM *vm = calloc(1, sizeof *vm);
    if (!vm)
        return NULL;
    if (atomic_flag_test_and_set(&active)) {
        free(vm);
        return NULL;
    }
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&vm->lock, &attr);
    pthread_mutexattr_destroy(&attr);
    vm->gc_threshold = 16u << 20;
    vm->sig_to_string = vm_intern(vm, "toString()Ljava/lang/String;");
    vm->main_thread = new_thread(vm);
    vm_register_core_natives(vm);
    vm_register_android_natives(vm);
    size_t size;
    const uint8_t *core = vm_core_dex(&size);
    char err[256];
    if (vm_add_dex(vm, core, size, err, sizeof err) != 0) {
        fprintf(stderr, "henge-vm: core dex: %s\n", err);
        vm_destroy(vm);
        return NULL;
    }
    size_t asize;
    const uint8_t *adex = vm_android_dex(&asize);
    if (adex && vm_add_dex(vm, adex, asize, err, sizeof err) != 0) {
        fprintf(stderr, "henge-vm: android dex: %s\n", err);
        vm_destroy(vm);
        return NULL;
    }
    vm->cls_object = vm_find_class(vm, "Ljava/lang/Object;");
    vm->cls_string = vm_find_class(vm, "Ljava/lang/String;");
    vm->cls_class = vm_find_class(vm, "Ljava/lang/Class;");
    vm->cls_throwable = vm_find_class(vm, "Ljava/lang/Throwable;");
    if (!vm->cls_object || !vm->cls_string || !vm->cls_class) {
        fprintf(stderr, "henge-vm: core classes are missing\n");
        vm_destroy(vm);
        return NULL;
    }
    if (vm_jni_init(vm) != 0) { vm_destroy(vm); return NULL; }
    return vm;
}

static uint64_t call_static_locked(Thread *t, const char *cls, const char *name, const char *proto, uint32_t *args)
{
    Class *c = vm_find_class(t->vm, cls);
    if (!c) {
        vm_throw(t, "Ljava/lang/NoClassDefFoundError;", cls);
        return 0;
    }
    if (vm_init_class(t, c) != 0)
        return 0;
    Method *m = vm_find_method(c, name, proto);
    if (!m) {
        vm_throw(t, "Ljava/lang/NoSuchMethodError;", name);
        return 0;
    }
    return vm_invoke(t, m, args);
}

uint64_t vm_call_static(Thread *t, const char *cls, const char *name, const char *proto, uint32_t *args)
{
    vm_enter(t);
    uint64_t result = call_static_locked(t, cls, name, proto, args);
    vm_leave(t);
    return result;
}

/* Release everything owned by the VM. DEX input buffers remain owned by the caller. */
void vm_destroy(VM *vm)
{
    if (!vm)
        return;
    /* Native libraries may retain JavaVM even after every worker detaches. Keep this VM
     * until process exit; the app permits only one guest per process. */
    if (vm_jni_has_libraries(vm)) return;
    vm_jni_destroy(vm);
    for (uint32_t r = 1; r < vm->table_size; r++)
        if (((uintptr_t)vm->table[r] & 1) == 0)
            free(vm->table[r]);
    free(vm->table);
    for (Thread *t = vm->threads; t;) {
        Thread *n = t->next;
        free(t->stack);
        free(t);
        t = n;
    }
    for (size_t i = 0; i < vm->nclasses; i++) {
        Class *c = vm->classes[i];
        /* Array classes borrow Object's vtable. Ordinary classes own theirs. */
        if (!c->array_kind)
            free(c->vtable);
        free(c->interfaces);
        free(c->fields);
        free(c->methods);
        free(c->statics);
        free(c->ref_offsets);
        free(c);
    }
    free(vm->classes);
    for (size_t i = 0; i < vm->ndex; i++) {
        dex_close(vm->dexes[i]);
        free(vm->dexes[i]);
    }
    free(vm->dexes);
    for (size_t i = 0; i < vm->cap_interned; i++)
        free(vm->interned[i]);
    free(vm->interned);
    free(vm->natives);
    free(vm->pins);
    free(vm->string_pool);
    free(vm->string_index);
    free(vm->class_index.entries);
    pthread_mutex_destroy(&vm->lock);
    free(vm);
    atomic_flag_clear(&active);
}
