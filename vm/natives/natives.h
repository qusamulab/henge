/* Shared calling convention and helpers for the VM's built-in native methods. */
#ifndef HENGE_NATIVES_H
#define HENGE_NATIVES_H

#include "../dex/descriptors.h"
#include "../vm.h"

#include <string.h>

#define NATIVE(name) static inline uint64_t name(Thread *t, uint32_t *a)
#define UNUSED (void)t; (void)a

static inline Object *obj(Thread *t, Ref r) { return vm_obj(t->vm, r); }
static inline double u2d(const uint32_t *w) { uint64_t v = vm_wide(w); double d; memcpy(&d, &v, 8); return d; }

/* The class a java.lang.Class object stands for: its first field holds the pointer. */
static inline Class *mirror_class(Thread *t, Ref mirror) { return (Class *)(uintptr_t)vm_wide(obj(t, mirror)->u.words); }

static inline int npe(Thread *t) { vm_throw(t, "Ljava/lang/NullPointerException;", NULL); return 0; }

/* Each file registers the methods it implements; core and android (natives_core.c, natives_android.c)
 * call the others. */
#define R(cls, name, proto, fn) vm_register_native(vm, cls, name, proto, fn)
void vm_register_class_natives(VM *vm);
void vm_register_thread_natives(VM *vm);
void vm_register_string_natives(VM *vm);
void vm_register_format_natives(VM *vm);
void vm_register_number_natives(VM *vm);
void vm_register_buffer_natives(VM *vm);
void vm_register_reflect_natives(VM *vm);
void vm_register_gles_natives(VM *vm);
void vm_register_egl_natives(VM *vm);
void vm_register_canvas_natives(VM *vm);
void vm_register_audio_natives(VM *vm);

uint64_t string_value_of(Thread *t, Ref value); /* String.valueOf(Object), natives_string.c */

#endif
