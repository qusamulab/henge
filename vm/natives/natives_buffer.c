/* java.nio.Buffer: element access and bulk copies over array or raw memory. */
#include "natives.h"

/* Offsets of Buffer's fields. Every VM loads the same core classes, so they never change. */
static struct { uint32_t hb, address, byte_offset, shift, big, position, capacity, direct; } f;

static void find_fields(VM *vm)
{
    if (f.shift) return;
    Class *c = vm_find_class(vm, "Ljava/nio/Buffer;");
    f.hb = vm_field_offset(c, "hb");
    f.address = vm_field_offset(c, "address");
    f.byte_offset = vm_field_offset(c, "byteOffset");
    f.big = vm_field_offset(c, "big");
    f.position = vm_field_offset(c, "position");
    f.capacity = vm_field_offset(c, "capacity");
    f.direct = vm_field_offset(c, "direct");
    f.shift = vm_field_offset(c, "elemShift");
}

static uint8_t *base(Thread *t, Object *b)
{
    Object *array = obj(t, b->u.words[f.hb]);
    return (array ? array->u.bytes : (uint8_t *)(uintptr_t)vm_wide(&b->u.words[f.address])) + b->u.words[f.byte_offset];
}

void *vm_buffer_position(Thread *t, Ref buffer)
{
    if (!buffer) return NULL;
    find_fields(t->vm);
    Object *b = obj(t, buffer);
    return base(t, b) + ((size_t)b->u.words[f.position] << b->u.words[f.shift]);
}

void *vm_direct_buffer(Thread *t, Ref buffer, int64_t *capacity)
{
    Object *b = obj(t, buffer);
    *capacity = -1;
    if (!b || !vm_instance_of(b->cls, vm_find_class(t->vm, "Ljava/nio/Buffer;"))) return NULL;
    find_fields(t->vm);
    if (!b->u.words[f.direct]) return NULL;
    *capacity = (int32_t)b->u.words[f.capacity];
    return base(t, b);
}

static uint64_t swap(uint64_t v, unsigned size)
{
    return size == 8 ? __builtin_bswap64(v) : size == 4 ? __builtin_bswap32((uint32_t)v) : size == 2 ? __builtin_bswap16((uint16_t)v) : v;
}

static void swap_all(uint8_t *p, size_t bytes, unsigned size)
{
    for (size_t i = 0; i < bytes; i += size) {
        uint64_t v = 0;
        memcpy(&v, p + i, size);
        v = swap(v, size);
        memcpy(p + i, &v, size);
    }
}

NATIVE(buffer_load)
{
    find_fields(t->vm);
    Object *b = obj(t, a[0]);
    uint64_t v = 0;
    memcpy(&v, base(t, b) + a[1], a[2]);
    if (b->u.words[f.big]) v = swap(v, a[2]);
    unsigned unused = 64 - 8 * a[2];
    return (uint64_t)((int64_t)(v << unused) >> unused);
}

NATIVE(buffer_store)
{
    find_fields(t->vm);
    Object *b = obj(t, a[0]);
    uint64_t v = vm_wide(&a[3]);
    if (b->u.words[f.big]) v = swap(v, a[2]);
    memcpy(base(t, b) + a[1], &v, a[2]);
    return 0;
}

/* Args: this, byte offset, array, first element, count. */
static void bulk(Thread *t, uint32_t *a, int to_buffer)
{
    find_fields(t->vm);
    Object *b = obj(t, a[0]);
    unsigned size = 1u << b->u.words[f.shift];
    uint8_t *memory = base(t, b) + a[1], *array = obj(t, a[2])->u.bytes + (size_t)a[3] * size;
    size_t bytes = (size_t)a[4] * size;
    uint8_t *to = to_buffer ? memory : array;
    memmove(to, to_buffer ? array : memory, bytes);
    if (b->u.words[f.big] && size > 1) swap_all(to, bytes, size);
}
NATIVE(buffer_read) { bulk(t, a, 0); return 0; }
NATIVE(buffer_write) { bulk(t, a, 1); return 0; }

NATIVE(buffer_move)
{
    find_fields(t->vm);
    Object *b = obj(t, a[0]), *src = obj(t, a[2]);
    uint32_t limit = src->u.words[vm_field_offset(src->cls, "limit")];
    memmove(base(t, b) + a[1], vm_buffer_position(t, a[2]), (size_t)(limit - src->u.words[f.position]) << src->u.words[f.shift]);
    return 0;
}

void vm_register_buffer_natives(VM *vm)
{
    R("Ljava/nio/Buffer;", "load", "(II)J", buffer_load);
    R("Ljava/nio/Buffer;", "store", "(IIJ)V", buffer_store);
    R("Ljava/nio/Buffer;", "read", "(ILjava/lang/Object;II)V", buffer_read);
    R("Ljava/nio/Buffer;", "write", "(ILjava/lang/Object;II)V", buffer_write);
    R("Ljava/nio/Buffer;", "move", "(ILjava/nio/Buffer;)V", buffer_move);
}
