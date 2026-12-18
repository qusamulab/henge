/* Class descriptors and method signatures are interned for the lifetime of their VM. */
#ifndef HENGE_DESCRIPTORS_H
#define HENGE_DESCRIPTORS_H

#include "vm.h"

uint32_t vm_hash_str(const char *s);
const char *vm_class_name(VM *vm, const char *descriptor);
const char *vm_signature(VM *vm, const char *name, const char *proto);
const char *vm_dex_signature(VM *vm, Dex *dex, uint32_t method_idx);
NativeFn vm_find_native(VM *vm, const char *cls, const char *sig);

#endif
