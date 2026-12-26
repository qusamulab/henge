/* VM lifetime, thread ownership and host entry points. */
#include "threads.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INITIAL_GC_THRESHOLD (16u << 20)
#define STOP_TIMEOUT_MS 2000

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
    size_t pin = vm_pin(vm, o); /* survives the constructor call below */
    Method *ctor = vm_find_method(c, "<init>", "(Ljava/lang/String;)V");
    if (ctor && msg) {
        uint32_t args[2] = {o, vm_new_string_utf8(t, msg)};
        vm_invoke(t, ctor, args);
    } else if ((ctor = vm_find_method(c, "<init>", "()V"))) {
        uint32_t args[1] = {o};
        vm_invoke(t, ctor, args);
    }
    vm_unpin(vm, pin);
    if (!t->exception) /* else the constructor's own exception wins */
        t->exception = o;
}

Thread *vm_main_thread(VM *vm) { return vm->main_thread; }

/* Registers the natives, loads the bundled class libraries and looks up the classes the VM itself needs. */
static int load_core(VM *vm)
{
    vm_register_core_natives(vm);
    vm_register_android_natives(vm);
    char err[256];
    size_t size;
    const uint8_t *dex = vm_core_dex(&size);
    if (vm_add_dex(vm, dex, size, err, sizeof err) != 0) {
        fprintf(stderr, "henge-vm: core dex: %s\n", err);
        return -1;
    }
    dex = vm_android_dex(&size);
    if (dex && vm_add_dex(vm, dex, size, err, sizeof err) != 0) {
        fprintf(stderr, "henge-vm: android dex: %s\n", err);
        return -1;
    }
    vm->cls_object = vm_find_class(vm, "Ljava/lang/Object;");
    vm->cls_string = vm_find_class(vm, "Ljava/lang/String;");
    vm->cls_class = vm_find_class(vm, "Ljava/lang/Class;");
    vm->cls_throwable = vm_find_class(vm, "Ljava/lang/Throwable;");
    if (!vm->cls_object || !vm->cls_string || !vm->cls_class) {
        fprintf(stderr, "henge-vm: core classes are missing\n");
        return -1;
    }
    return 0;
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
    vm_lock_init(vm);
    vm->gc_threshold = INITIAL_GC_THRESHOLD;
    vm->sig_to_string = vm_intern(vm, "toString()Ljava/lang/String;");
    vm->main_thread = vm_attach_thread(vm);
    if (!vm->main_thread || load_core(vm) != 0 || vm_jni_init(vm) != 0) {
        vm_destroy(vm);
        return NULL;
    }
    /* Never constructed: handlers do not run while a thread is being stopped. */
    vm->stop_error = vm_new_object(vm->main_thread, vm_find_class(vm, "Ljava/lang/Error;"));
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

static void free_objects(VM *vm)
{
    for (uint32_t r = 1; r < vm->table_size; r++)
        if (((uintptr_t)vm->table[r] & 1) == 0) /* else a free-list link */
            free(vm->table[r]);
    free(vm->table);
}

static void free_threads(VM *vm)
{
    for (Thread *t = vm->threads; t;) {
        Thread *next = t->next;
        vm_free_thread(t);
        t = next;
    }
}

static void free_class(Class *c)
{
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

/* Release everything owned by the VM. DEX input buffers remain owned by the caller. */
void vm_destroy(VM *vm)
{
    if (!vm)
        return;
    /* Native libraries may retain JavaVM even after every worker detaches. Keep this VM
     * until process exit; the app permits only one guest per process. */
    if (vm->main_thread && vm_stop_java_threads(vm->main_thread, STOP_TIMEOUT_MS) != 0) return;
    if (vm_jni_has_libraries(vm)) return;
    vm_jni_destroy(vm);
    vm_release_peers(vm);
    free_objects(vm);
    free_threads(vm);
    for (size_t i = 0; i < vm->nclasses; i++)
        free_class(vm->classes[i]);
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
