/* Descriptor interning, signature construction and native method registration. */
#include "descriptors.h"
#include "dex_read.h"

#include <stdlib.h>
#include <string.h>

uint32_t vm_hash_str(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}

const char *vm_intern(VM *vm, const char *s)
{
    if (vm->ninterned * 2 >= vm->cap_interned) {
        size_t cap = vm->cap_interned ? vm->cap_interned * 2 : 4096;
        char **n = calloc(cap, sizeof *n);
        for (size_t i = 0; i < vm->cap_interned; i++) {
            if (!vm->interned[i]) continue;
            size_t k = vm_hash_str(vm->interned[i]) & (cap - 1);
            while (n[k]) k = (k + 1) & (cap - 1);
            n[k] = vm->interned[i];
        }
        free(vm->interned);
        vm->interned = n;
        vm->cap_interned = cap;
    }
    size_t k = vm_hash_str(s) & (vm->cap_interned - 1);
    while (vm->interned[k]) {
        if (strcmp(vm->interned[k], s) == 0)
            return vm->interned[k];
        k = (k + 1) & (vm->cap_interned - 1);
    }
    vm->interned[k] = strdup(s);
    vm->ninterned++;
    return vm->interned[k];
}

/* Only these reserved packages are namespaced by the guest class library. */
static int needs_remap(const char *p)
{
    return !strncmp(p, "Ldalvik/", 8) || !strncmp(p, "Llibcore/", 9) || !strncmp(p, "Lsun/", 5);
}

#define RUNTIME_PREFIX "henge/rt/"

/* Accept an array descriptor or a complete method prototype. Do not truncate long
 * signatures or interpret a letter L within a class name as another type. */
static const char *canonical(VM *vm, const char *name, const char *types)
{
    size_t len = strlen(name);
    size_t size = len + strlen(types) + 1;
    for (const char *p = types; *p; p++) {
        if (*p != 'L') continue;
        if (needs_remap(p)) size += sizeof RUNTIME_PREFIX - 1;
        const char *end = strchr(p, ';');
        if (!end) break;
        p = end;
    }
    char *buf = malloc(size);
    memcpy(buf, name, len);
    char *out = buf + len;
    for (const char *p = types; *p; ) {
        if (*p != 'L') {
            *out++ = *p++;
            continue;
        }
        if (needs_remap(p)) {
            *out++ = *p++;
            memcpy(out, RUNTIME_PREFIX, sizeof RUNTIME_PREFIX - 1);
            out += sizeof RUNTIME_PREFIX - 1;
        }
        do { *out++ = *p++; } while (*p && p[-1] != ';');
    }
    *out = 0;
    const char *result = vm_intern(vm, buf);
    free(buf);
    return result;
}

const char *vm_class_name(VM *vm, const char *descriptor)
{
    const char *type = descriptor;
    while (*type == '[') type++;
    return needs_remap(type) ? canonical(vm, "", descriptor) : vm_intern(vm, descriptor);
}

const char *vm_signature(VM *vm, const char *name, const char *proto)
{
    return canonical(vm, name, proto);
}

const char *vm_dex_signature(VM *vm, Dex *dex, uint32_t method_idx)
{
    if (dex->msigs[method_idx]) return dex->msigs[method_idx];
    const uint8_t *mid = dex->method_ids + method_idx * 8;
    const char *name = dex_string(dex, rd32(mid + 4));
    const uint8_t *proto = dex->proto_ids + rd16(mid + 2) * 12;
    const char *ret = dex_type(dex, rd32(proto + 4));
    uint32_t off = rd32(proto + 8);
    const uint8_t *params = dex->data + off;
    uint32_t count = off ? rd32(params) : 0;
    size_t size = strlen(ret) + 3; /* parentheses and terminator */
    for (uint32_t i = 0; i < count; i++)
        size += strlen(dex_type(dex, rd16(params + 4 + i * 2)));
    char *buf = malloc(size);
    char *out = buf;
    *out++ = '(';
    for (uint32_t i = 0; i < count; i++) {
        const char *param = dex_type(dex, rd16(params + 4 + i * 2));
        size_t n = strlen(param);
        memcpy(out, param, n);
        out += n;
    }
    *out++ = ')';
    memcpy(out, ret, strlen(ret) + 1);
    dex->msigs[method_idx] = vm_signature(vm, name, buf);
    free(buf);
    return dex->msigs[method_idx];
}

uint16_t vm_sig_arg_words(const char *sig, int is_static)
{
    uint16_t w = is_static ? 0 : 1;
    const char *p = strchr(sig, '(') + 1;
    while (*p != ')') {
        if (*p == 'J' || *p == 'D') { w += 2; p++; }
        else if (*p == 'L') { w++; p = strchr(p, ';') + 1; }
        else if (*p == '[') { w++; while (*p == '[') p++; if (*p == 'L') p = strchr(p, ';') + 1; else p++; }
        else { w++; p++; }
    }
    return w;
}

/* Class names and signatures are already interned, so registration needs no
 * separately allocated and concatenated "class.method" keys. */
struct native_entry {
    const char *cls, *sig;
    NativeFn fn;
};

void vm_register_native(VM *vm, const char *cls, const char *name, const char *proto, NativeFn fn)
{
    if (vm->nnatives == vm->cap_natives) {
        vm->cap_natives = vm->cap_natives ? vm->cap_natives * 2 : 512;
        vm->natives = realloc(vm->natives, vm->cap_natives * sizeof *vm->natives);
    }
    vm->natives[vm->nnatives++] = (struct native_entry){
        vm_class_name(vm, cls), vm_signature(vm, name, proto), fn
    };
}

NativeFn vm_find_native(VM *vm, const char *cls, const char *sig)
{
    for (size_t i = 0; i < vm->nnatives; i++) {
        const struct native_entry *entry = &vm->natives[i];
        if (entry->cls == cls && entry->sig == sig) return entry->fn;
    }
    return NULL;
}
