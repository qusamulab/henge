/* Repeated VM lifetimes, GC accounting and cleanup after failed APK startup. */
#include "vm/dex/descriptors.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void exercise_vm(void)
{
    VM *vm = vm_create();
    assert(vm);
    assert(vm_create() == NULL); /* A second VM must not replace live JNI callbacks. */
    Thread *t = vm_main_thread(vm);

    /* Class lookup and native registration share canonical descriptors. */
    assert(vm_class_name(vm, "[[Lsun/Thing;") == vm_intern(vm, "[[Lhenge/rt/sun/Thing;"));
    assert(vm_signature(vm, "read", "(Llibcore/A;[Lsun/B;)Ldalvik/C;") ==
           vm_intern(vm, "read(Lhenge/rt/libcore/A;[Lhenge/rt/sun/B;)Lhenge/rt/dalvik/C;"));
    char long_name[1600];
    memset(long_name, 'x', sizeof long_name - 1);
    long_name[sizeof long_name - 1] = 0;
    assert(vm_signature(vm, long_name, "()I") != vm_signature(vm, long_name, "()V"));
    const char *length = vm_signature(vm, "length", "()I");
    assert(vm_find_native(vm, vm->cls_string->name, length) == vm_find_method(vm->cls_string, "length", "()I")->native);
    assert(vm_find_native(vm, vm->cls_string->name, length) != NULL);

    /* String constructors replace a placeholder without retaining the old allocation. */
    Ref s = vm_new_object(t, vm->cls_string);
    uint16_t chars[] = {'h', 'e', 'n', 'g', 'e'};
    vm_string_set(vm, s, chars, 5);
    size_t bytes = vm->live_bytes;
    for (int i = 0; i < 100; i++)
        vm_string_set(vm, s, chars, 5);
    assert(vm->live_bytes == bytes);
    vm_pin(vm, s);
    vm_gc(t);
    assert(vm->live_bytes == bytes);
    assert(vm_obj(vm, s)->length == 5);

    /* Arrays borrow Object's vtable; destruction must not free it twice. */
    Ref dead = vm_new_array(t, vm_array_class(vm, "[I"), 128);
    assert(dead && vm->live_bytes > bytes);
    vm_gc(t);
    assert(vm_obj(vm, dead) == NULL && vm->live_bytes == bytes);
    assert(vm_primitive_class(vm, 'I'));
    assert(vm_array_class(vm, "[Ljava/lang/String;"));
    assert(vm_find_method(vm->cls_string, "length", "()I"));

    /* Exercise intern-index growth, duplicate lookup and GC roots. */
    for (int i = 0; i < 2048; i++) {
        char buf[32];
        snprintf(buf, sizeof buf, "intern-%d", i);
        Ref first = vm_intern_string(t, vm_new_string_utf8(t, buf));
        Ref second = vm_intern_string(t, vm_new_string_utf8(t, buf));
        assert(first == second);
    }
    vm_gc(t);
    Ref first = vm_intern_string(t, vm_new_string_utf8(t, "intern-1024"));
    assert(vm_obj(vm, first)->length == strlen("intern-1024"));
    assert(!t->exception);
    vm_destroy(vm);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    for (int i = 0; i < 3; i++) {
        exercise_vm();
        struct vm_host_opts opts = {.apk_path = argv[1]};
        char err[256] = "";
        /* The NativeActivity fixture has a launcher but no DEX. */
        assert(vm_host_start(&opts, err, sizeof err) == NULL);
        assert(strstr(err, "no classes.dex"));
        assert(vm_android_log == NULL && vm_asset_reader == NULL);
    }
    vm_destroy(NULL);
    puts("PASS: test_vm_lifecycle (3 VM restarts and failed host starts)");
    return 0;
}
