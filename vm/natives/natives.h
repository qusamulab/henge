/* Shared calling convention and helpers for the VM's built-in native methods. */
#ifndef HENGE_NATIVES_H
#define HENGE_NATIVES_H

#include "../vm.h"
#include <string.h>

#define NATIVE(name) static inline uint64_t name(Thread *t, uint32_t *a)
#define UNUSED (void)t; (void)a

static inline Object *obj(Thread *t, Ref r) { return vm_obj(t->vm, r); }
static inline double u2d(const uint32_t *w) { uint64_t v = vm_wide(w); double d; memcpy(&d, &v, 8); return d; }

static inline int npe(Thread *t) { vm_throw(t, "Ljava/lang/NullPointerException;", NULL); return 0; }

#define R(cls, name, proto, fn) vm_register_native(vm, cls, name, proto, fn)
void vm_register_string_natives(VM *vm);
void vm_register_number_natives(VM *vm);
void vm_register_buffer_natives(VM *vm);
void vm_register_reflect_natives(VM *vm);

#endif
