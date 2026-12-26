/* The bytecode interpreter: every Dalvik opcode a normal app compiler emits, except
 * invoke-polymorphic / invoke-custom / method handles. */
#include "arith.h"
#include "dex/dex_read.h"
#include "opcodes.h"
#include "threads.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRY_ITEM_SIZE 8
#define MAX_DEPTH 1000 /* the VM runs on a thread with a large C stack */

/* Wide values take two registers, low word first. */
static inline uint64_t rw(const uint32_t *r) { uint64_t v; memcpy(&v, r, 8); return v; }
static inline void ww(uint32_t *r, uint64_t v) { memcpy(r, &v, 8); }
static inline double u2d(uint64_t v) { double d; memcpy(&d, &v, 8); return d; }

/* A 32-bit operand, stored as two code units. */
static inline int32_t code_s32(const uint16_t *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 16); }

/* Finds the handler for an exception thrown at dex_pc; returns the handler address or -1. */
static int32_t find_handler(Thread *t, Method *m, uint32_t dex_pc, Object *exc)
{
    if (!m->tries)
        return -1;
    const uint8_t *tries = m->tries_data;
    const uint8_t *handlers = tries + (size_t)m->tries * TRY_ITEM_SIZE;
    for (uint16_t i = 0; i < m->tries; i++) {
        const uint8_t *item = tries + (size_t)i * TRY_ITEM_SIZE;
        uint32_t start = rd32(item), count = rd16(item + 4), off = rd16(item + 6);
        if (dex_pc < start || dex_pc >= start + count)
            continue;
        const uint8_t *h = handlers + off;
        int32_t size = dex_sleb(&h);
        int32_t n = size < 0 ? -size : size;
        for (int32_t k = 0; k < n; k++) {
            uint32_t type_idx = dex_uleb(&h);
            uint32_t addr = dex_uleb(&h);
            Class *c = m->dex->classes_by_type[type_idx];
            if (!c) {
                c = vm_find_class(t->vm, dex_type(m->dex, type_idx));
                m->dex->classes_by_type[type_idx] = c;
            }
            if (c && vm_instance_of(exc->cls, c))
                return (int32_t)addr;
        }
        if (size <= 0)
            return (int32_t)dex_uleb(&h); /* catch-all */
    }
    return -1;
}

/* regs[d] = regs[a] op regs[b], where k counts from add-int in opcode order: 11 int operations, 11 long,
 * 5 float, 5 double. Returns 0 for an integer division by zero. */
static inline __attribute__((always_inline)) int binary_op(uint32_t *regs, unsigned k, uint32_t d, uint32_t a, uint32_t b)
{
    if (k < 0x0b)
        return arith_int(k, (int32_t)regs[a], (int32_t)regs[b], &regs[d]);
    if (k < 0x16) {
        k -= 0x0b;
        uint64_t r;
        int64_t y = k >= ARITH_SHL ? (int64_t)regs[b] : (int64_t)rw(&regs[b]); /* shift distances are ints */
        if (!arith_long(k, (int64_t)rw(&regs[a]), y, &r))
            return 0;
        ww(&regs[d], r);
    } else if (k < 0x1b) {
        regs[d] = f2u(arith_float(k - 0x16, u2f(regs[a]), u2f(regs[b])));
    } else {
        ww(&regs[d], d2u(arith_double(k - 0x1b, u2d(rw(&regs[a])), u2d(rw(&regs[b])))));
    }
    return 1;
}

/* x op literal; the subtraction is reversed (rsub-int). */
static inline __attribute__((always_inline)) int literal_op(unsigned op, uint32_t x, int32_t literal, uint32_t *r)
{
    return op == ARITH_SUB ? arith_int(op, literal, (int32_t)x, r) : arith_int(op, (int32_t)x, literal, r);
}

/* The operations both literal encodings have, and all 32 that binary_op numbers. */
#define EACH_LITERAL_OP(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7)
#define EACH_BINARY_OP(X) \
    EACH_LITERAL_OP(X) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15) \
    X(16) X(17) X(18) X(19) X(20) X(21) X(22) X(23) X(24) X(25) X(26) X(27) X(28) X(29) X(30) X(31)

/* The five register numbers a non-range invoke or filled-new-array can name. */
static inline __attribute__((always_inline)) void argument_registers(const uint16_t *pc, uint32_t regs[5])
{
    for (unsigned i = 0; i < 4; i++) regs[i] = pc[2] >> (4 * i) & 0xf;
    regs[4] = pc[0] >> 8 & 0xf;
}

/* A field word as its register value. `variant` counts from iget / sget in opcode order. */
static inline __attribute__((always_inline)) uint32_t load_field(unsigned variant, uint32_t word)
{
    switch (variant) {
    case OP_IGET_BOOLEAN - OP_IGET: return word & 0xff;
    case OP_IGET_BYTE - OP_IGET: return (uint32_t)(int32_t)(int8_t)word;
    case OP_IGET_CHAR - OP_IGET: return word & 0xffff;
    case OP_IGET_SHORT - OP_IGET: return (uint32_t)(int32_t)(int16_t)word;
    default: return word;
    }
}

/* The result of cmpl / cmpg; they differ in what a NaN operand gives. */
static inline __attribute__((always_inline)) uint32_t compare_real(double a, double b, int if_nan)
{
    return (uint32_t)(a != a || b != b ? if_nan : a == b ? 0 : a < b ? -1 : 1);
}

static __attribute__((noinline, cold)) void throw_index(Thread *t, uint32_t index, uint32_t length)
{
    char msg[64];
    snprintf(msg, sizeof msg, "index=%d length=%u", (int)index, length);
    vm_throw(t, "Ljava/lang/ArrayIndexOutOfBoundsException;", msg);
}

/* In opcode order, for invoke-kind and invoke-kind/range. */
enum invoke_kind { INVOKE_VIRTUAL, INVOKE_SUPER, INVOKE_DIRECT, INVOKE_STATIC, INVOKE_INTERFACE };

/* The method an invoke of `named` in `caller` runs, or NULL with an exception pending. */
static inline __attribute__((always_inline)) Method *select_target(Thread *t, Method *caller, Method *named,
                                                                   enum invoke_kind kind, Ref receiver)
{
    if (kind == INVOKE_STATIC)
        return named->cls->state == CLASS_INITIALIZED || vm_init_class(t, named->cls) == 0 ? named : NULL;
    if (!receiver) {
        vm_throw(t, "Ljava/lang/NullPointerException;", named->sig);
        return NULL;
    }
    if (kind == INVOKE_VIRTUAL || kind == INVOKE_INTERFACE) {
        Method *found = vm_lookup_virtual(vm_obj(t->vm, receiver)->cls, named->sig);
        if (!found) vm_throw(t, "Ljava/lang/AbstractMethodError;", named->sig);
        return found;
    }
    if (kind == INVOKE_SUPER && caller->cls->super) {
        Method *found = vm_lookup_virtual(caller->cls->super, named->sig);
        if (found) return found;
    }
    return named;
}

/* Only native methods: compilers emit monitor instructions in the others. */
static uint64_t invoke_synchronized(Thread *t, Method *m, uint32_t *args)
{
    Ref monitor = m->access & ACC_STATIC ? vm_class_object(t, m->cls) : args[0];
    if (vm_monitor_enter(t, monitor) != 0) return 0;
    uint64_t result = vm_jni_invoke(t, m, args);
    Ref pending = t->exception;
    t->exception = 0;
    if (vm_monitor_exit(t, monitor) != 0) return 0;
    t->exception = pending;
    return result;
}

static uint64_t invoke_locked(Thread *t, Method *m, uint32_t *args)
{
    VM *vm = t->vm;
    if (m->native)
        return m->native(t, args);
    if (m->access & ACC_NATIVE)
        return m->access & ACC_SYNCHRONIZED ? invoke_synchronized(t, m, args) : vm_jni_invoke(t, m, args);
    if (!m->insns) {
        char msg[512];
        snprintf(msg, sizeof msg, "%s.%s", m->cls->name, m->sig);
        vm_throw(t, (m->access & ACC_ABSTRACT) ? "Ljava/lang/AbstractMethodError;" : "Ljava/lang/UnsatisfiedLinkError;", msg);
        return 0;
    }
    if (t->depth >= MAX_DEPTH - 3 && getenv("HENGE_VM_TRACE")) fprintf(stderr, "deep call: %s.%s\n", m->cls->name, m->sig);
    if (t->depth >= MAX_DEPTH || t->sp + m->registers + 8 > t->stack_end) {
        vm_throw(t, "Ljava/lang/StackOverflowError;", NULL);
        return 0;
    }
    t->depth++;
    uint32_t *regs = t->sp;
    uint32_t *frame_base = regs;
    t->sp += m->registers;
    memset(regs, 0, (size_t)m->registers * 4);
    for (uint16_t i = 0; i < m->ins; i++)
        regs[m->registers - m->ins + i] = args[i];

    Dex *dex = m->dex;
    const uint16_t *insns = m->insns;
    const uint16_t *pc = insns;
    uint64_t result = 0;
    Ref caught = 0;

/* Operands: VA is an 8-bit register number, NA and NB are 4-bit ones, S16 / S32 are literals or
 * offsets in the code units after the first. */
#define OPCODE (inst & 0xff)
#define VA ((inst >> 8) & 0xff)
#define NA ((inst >> 8) & 0xf)
#define NB ((inst >> 12) & 0xf)
#define S16(i) ((int16_t)pc[i])
#define S32(i) code_s32(pc + (i))
#define NEXT(n) do { pc += (n); goto next; } while (0)
#define THROW_NEW(cls, msg) do { vm_throw(t, cls, msg); goto exception; } while (0)
#define NULLCHK(r) do { if ((r) == 0) THROW_NEW("Ljava/lang/NullPointerException;", NULL); } while (0)
#define SAFEPOINT() do { if (vm_wants_attention(vm)) { vm_safepoint(t); if (t->exception) goto exception; } } while (0)
#define BRANCH(off) do { int32_t o_ = (off); pc += o_; if (o_ <= 0) SAFEPOINT(); goto next; } while (0)

next:;
    uint16_t inst = *pc;
    switch (OPCODE) {
    case OP_NOP: NEXT(1);

    /* moves, returns and constants */
    case OP_MOVE: regs[NA] = regs[NB]; NEXT(1);
    case OP_MOVE_FROM16: regs[VA] = regs[pc[1]]; NEXT(2);
    case OP_MOVE_16: regs[pc[1]] = regs[pc[2]]; NEXT(3);
    case OP_MOVE_WIDE: ww(&regs[NA], rw(&regs[NB])); NEXT(1);
    case OP_MOVE_WIDE_FROM16: ww(&regs[VA], rw(&regs[pc[1]])); NEXT(2);
    case OP_MOVE_WIDE_16: ww(&regs[pc[1]], rw(&regs[pc[2]])); NEXT(3);
    case OP_MOVE_OBJECT: regs[NA] = regs[NB]; NEXT(1);
    case OP_MOVE_OBJECT_FROM16: regs[VA] = regs[pc[1]]; NEXT(2);
    case OP_MOVE_OBJECT_16: regs[pc[1]] = regs[pc[2]]; NEXT(3);
    case OP_MOVE_RESULT: regs[VA] = (uint32_t)result; NEXT(1);
    case OP_MOVE_RESULT_WIDE: ww(&regs[VA], result); NEXT(1);
    case OP_MOVE_RESULT_OBJECT: regs[VA] = (uint32_t)result; NEXT(1);
    case OP_MOVE_EXCEPTION: regs[VA] = caught; caught = 0; NEXT(1);
    case OP_RETURN_VOID: result = 0; goto done;
    case OP_RETURN: result = regs[VA]; goto done;
    case OP_RETURN_WIDE: result = rw(&regs[VA]); goto done;
    case OP_RETURN_OBJECT: result = regs[VA]; goto done;
    case OP_CONST_4: regs[NA] = (uint32_t)((int32_t)(int8_t)(NB << 4) >> 4); NEXT(1);
    case OP_CONST_16: regs[VA] = (uint32_t)(int32_t)S16(1); NEXT(2);
    case OP_CONST: regs[VA] = (uint32_t)S32(1); NEXT(3);
    case OP_CONST_HIGH16: regs[VA] = (uint32_t)pc[1] << 16; NEXT(2);
    case OP_CONST_WIDE_16: ww(&regs[VA], (uint64_t)(int64_t)S16(1)); NEXT(2);
    case OP_CONST_WIDE_32: ww(&regs[VA], (uint64_t)(int64_t)S32(1)); NEXT(3);
    case OP_CONST_WIDE: ww(&regs[VA], (uint64_t)(uint32_t)S32(1) | (uint64_t)(uint32_t)S32(3) << 32); NEXT(5);
    case OP_CONST_WIDE_HIGH16: ww(&regs[VA], (uint64_t)pc[1] << 48); NEXT(2);
    case OP_CONST_STRING: case OP_CONST_STRING_JUMBO: {
        uint32_t sidx = OPCODE == OP_CONST_STRING ? pc[1] : (uint32_t)S32(1);
        Ref s = dex->res_strings[sidx];
        if (!s) {
            s = vm_intern_string(t, vm_new_string_utf8(t, dex_string(dex, sidx)));
            dex->res_strings[sidx] = s;
        }
        regs[VA] = s;
        NEXT(OPCODE == OP_CONST_STRING ? 2 : 3);
    }
    case OP_CONST_CLASS: {
        Class *c = vm_resolve_type(t, dex, pc[1]);
        if (!c) goto exception;
        regs[VA] = vm_class_object(t, c);
        NEXT(2);
    }

    /* objects and arrays */
    case OP_MONITOR_ENTER: NULLCHK(regs[VA]); if (vm_monitor_enter(t, regs[VA]) != 0) goto exception; NEXT(1);
    case OP_MONITOR_EXIT: NULLCHK(regs[VA]); if (vm_monitor_exit(t, regs[VA]) != 0) goto exception; NEXT(1);
    case OP_CHECK_CAST: {
        Ref r = regs[VA];
        if (r) {
            Class *c = vm_resolve_type(t, dex, pc[1]);
            if (!c) goto exception;
            if (!vm_instance_of(vm_obj(vm, r)->cls, c)) {
                char msg[256];
                snprintf(msg, sizeof msg, "%s cannot be cast to %s", vm_obj(vm, r)->cls->name, c->name);
                THROW_NEW("Ljava/lang/ClassCastException;", msg);
            }
        }
        NEXT(2);
    }
    case OP_INSTANCE_OF: {
        Ref r = regs[NB];
        Class *c = vm_resolve_type(t, dex, pc[1]);
        if (!c) goto exception;
        regs[NA] = r && vm_instance_of(vm_obj(vm, r)->cls, c);
        NEXT(2);
    }
    case OP_ARRAY_LENGTH: {
        Ref r = regs[NB];
        NULLCHK(r);
        regs[NA] = vm_obj(vm, r)->length;
        NEXT(1);
    }
    case OP_NEW_INSTANCE: {
        Class *c = vm_resolve_type(t, dex, pc[1]);
        if (!c || vm_init_class(t, c) != 0) goto exception;
        if (c->access & (ACC_ABSTRACT | ACC_INTERFACE)) THROW_NEW("Ljava/lang/InstantiationError;", c->name);
        regs[VA] = c == vm->cls_string ? vm_new_string_utf16(t, NULL, 0) : vm_new_object(t, c);
        NEXT(2);
    }
    case OP_NEW_ARRAY: {
        Class *c = vm_resolve_type(t, dex, pc[1]);
        if (!c) goto exception;
        int32_t n = (int32_t)regs[NB];
        if (n < 0) { char msg[32]; snprintf(msg, sizeof msg, "%d", n); THROW_NEW("Ljava/lang/NegativeArraySizeException;", msg); }
        Ref a = vm_new_array(t, c, (uint32_t)n);
        if (t->exception) goto exception;
        regs[NA] = a;
        NEXT(2);
    }
    case OP_FILLED_NEW_ARRAY: case OP_FILLED_NEW_ARRAY_RANGE: {
        Class *c = vm_resolve_type(t, dex, pc[1]);
        if (!c) goto exception;
        int range = OPCODE == OP_FILLED_NEW_ARRAY_RANGE;
        uint32_t count = range ? VA : NB, list[5];
        if (!range) argument_registers(pc, list);
        Ref a = vm_new_array(t, c, count);
        if (t->exception) goto exception;
        Object *ao = vm_obj(vm, a);
        uint32_t es = vm_elem_size(c->array_kind);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t v = regs[range ? pc[2] + i : list[i]];
            if (es == 1) ao->u.bytes[i] = (uint8_t)v;
            else if (es == 2) ((uint16_t *)ao->u.bytes)[i] = (uint16_t)v;
            else ((uint32_t *)ao->u.bytes)[i] = v;
        }
        result = a;
        NEXT(3);
    }
    case OP_FILL_ARRAY_DATA: {
        Ref r = regs[VA];
        NULLCHK(r);
        Object *ao = vm_obj(vm, r);
        const uint16_t *pay = pc + S32(1);
        uint32_t width = pay[1], size = (uint32_t)code_s32(pay + 2);
        if (size > ao->length) THROW_NEW("Ljava/lang/ArrayIndexOutOfBoundsException;", "fill-array-data");
        memcpy(ao->u.bytes, pay + 4, (size_t)size * width);
        NEXT(3);
    }

    /* control flow */
    case OP_THROW: {
        Ref r = regs[VA];
        NULLCHK(r);
        t->exception = r;
        goto exception;
    }
    case OP_GOTO: BRANCH((int8_t)(inst >> 8));
    case OP_GOTO_16: BRANCH(S16(1));
    case OP_GOTO_32: BRANCH(S32(1));
    case OP_PACKED_SWITCH: {
        int32_t v = (int32_t)regs[VA];
        const uint16_t *pay = pc + S32(1);
        uint16_t size = pay[1];
        int32_t first = code_s32(pay + 2);
        if (v >= first && (int64_t)v - first < size) BRANCH(code_s32(pay + 4 + 2 * (size_t)(v - first)));
        NEXT(3);
    }
    case OP_SPARSE_SWITCH: {
        int32_t v = (int32_t)regs[VA];
        const uint16_t *pay = pc + S32(1);
        uint16_t size = pay[1];
        const uint16_t *keys = pay + 2, *targets = keys + 2 * (size_t)size;
        for (uint16_t i = 0; i < size; i++)
            if (code_s32(keys + 2 * i) == v) BRANCH(code_s32(targets + 2 * i));
        NEXT(3);
    }
    case OP_CMPL_FLOAT: case OP_CMPG_FLOAT:
        regs[VA] = compare_real(u2f(regs[pc[1] & 0xff]), u2f(regs[pc[1] >> 8]), OPCODE == OP_CMPL_FLOAT ? -1 : 1);
        NEXT(2);
    case OP_CMPL_DOUBLE: case OP_CMPG_DOUBLE:
        regs[VA] = compare_real(u2d(rw(&regs[pc[1] & 0xff])), u2d(rw(&regs[pc[1] >> 8])), OPCODE == OP_CMPL_DOUBLE ? -1 : 1);
        NEXT(2);
    case OP_CMP_LONG: {
        int64_t a = (int64_t)rw(&regs[pc[1] & 0xff]), b = (int64_t)rw(&regs[pc[1] >> 8]);
        regs[VA] = (uint32_t)(a == b ? 0 : a < b ? -1 : 1);
        NEXT(2);
    }
#define IF2(op, cond) case op: if ((int32_t)regs[NA] cond (int32_t)regs[NB]) BRANCH(S16(1)); NEXT(2);
    IF2(OP_IF_EQ, ==) IF2(OP_IF_NE, !=) IF2(OP_IF_LT, <) IF2(OP_IF_GE, >=) IF2(OP_IF_GT, >) IF2(OP_IF_LE, <=)
#define IFZ(op, cond) case op: if ((int32_t)regs[VA] cond 0) BRANCH(S16(1)); NEXT(2);
    IFZ(OP_IF_EQZ, ==) IFZ(OP_IF_NEZ, !=) IFZ(OP_IF_LTZ, <) IFZ(OP_IF_GEZ, >=) IFZ(OP_IF_GTZ, >) IFZ(OP_IF_LEZ, <=)

    /* aget / aput */
#define ARRAY_ACCESS \
    Ref ar = regs[pc[1] & 0xff]; uint32_t ix = regs[pc[1] >> 8]; \
    NULLCHK(ar); Object *ao = vm_obj(vm, ar); \
    if (ix >= ao->length) { throw_index(t, ix, ao->length); goto exception; }
    case OP_AGET: { ARRAY_ACCESS regs[VA] = ((uint32_t *)ao->u.bytes)[ix]; NEXT(2); }
    case OP_AGET_WIDE: { ARRAY_ACCESS ww(&regs[VA], ((uint64_t *)ao->u.bytes)[ix]); NEXT(2); }
    case OP_AGET_OBJECT: { ARRAY_ACCESS regs[VA] = ((uint32_t *)ao->u.bytes)[ix]; NEXT(2); }
    case OP_AGET_BOOLEAN: { ARRAY_ACCESS regs[VA] = ao->u.bytes[ix]; NEXT(2); }
    case OP_AGET_BYTE: { ARRAY_ACCESS regs[VA] = (uint32_t)(int32_t)(int8_t)ao->u.bytes[ix]; NEXT(2); }
    case OP_AGET_CHAR: { ARRAY_ACCESS regs[VA] = ((uint16_t *)ao->u.bytes)[ix]; NEXT(2); }
    case OP_AGET_SHORT: { ARRAY_ACCESS regs[VA] = (uint32_t)(int32_t)((int16_t *)ao->u.bytes)[ix]; NEXT(2); }
    case OP_APUT: { ARRAY_ACCESS ((uint32_t *)ao->u.bytes)[ix] = regs[VA]; NEXT(2); }
    case OP_APUT_WIDE: { ARRAY_ACCESS ((uint64_t *)ao->u.bytes)[ix] = rw(&regs[VA]); NEXT(2); }
    case OP_APUT_OBJECT: { ARRAY_ACCESS ((uint32_t *)ao->u.bytes)[ix] = regs[VA]; NEXT(2); }
    case OP_APUT_BOOLEAN: case OP_APUT_BYTE: { ARRAY_ACCESS ao->u.bytes[ix] = (uint8_t)regs[VA]; NEXT(2); }
    case OP_APUT_CHAR: case OP_APUT_SHORT: { ARRAY_ACCESS ((uint16_t *)ao->u.bytes)[ix] = (uint16_t)regs[VA]; NEXT(2); }

    /* iget / iput */
#define INSTANCE_FIELD \
    Ref ir = regs[NB]; NULLCHK(ir); \
    Field *f = vm_resolve_field(t, dex, pc[1]); if (!f) goto exception; \
    Object *io = vm_obj(vm, ir);
    case OP_IGET: case OP_IGET_OBJECT: case OP_IGET_BOOLEAN: case OP_IGET_BYTE: case OP_IGET_CHAR: case OP_IGET_SHORT: {
        INSTANCE_FIELD
        regs[NA] = load_field(OPCODE - OP_IGET, io->u.words[f->offset]);
        NEXT(2);
    }
    case OP_IGET_WIDE: { INSTANCE_FIELD ww(&regs[NA], vm_wide(&io->u.words[f->offset])); NEXT(2); }
    case OP_IPUT: case OP_IPUT_OBJECT: case OP_IPUT_BOOLEAN: case OP_IPUT_BYTE: case OP_IPUT_CHAR: case OP_IPUT_SHORT:
        { INSTANCE_FIELD io->u.words[f->offset] = regs[NA]; NEXT(2); }
    case OP_IPUT_WIDE: { INSTANCE_FIELD io->u.words[f->offset] = regs[NA]; io->u.words[f->offset + 1] = regs[NA + 1]; NEXT(2); }

    /* sget / sput */
#define STATIC_FIELD \
    Field *f = vm_resolve_field(t, dex, pc[1]); if (!f) goto exception; \
    if (f->cls->state != CLASS_INITIALIZED && vm_init_class(t, f->cls) != 0) goto exception;
    case OP_SGET: case OP_SGET_OBJECT: case OP_SGET_BOOLEAN: case OP_SGET_BYTE: case OP_SGET_CHAR: case OP_SGET_SHORT: {
        STATIC_FIELD
        regs[VA] = load_field(OPCODE - OP_SGET, f->cls->statics[f->offset]);
        NEXT(2);
    }
    case OP_SGET_WIDE: { STATIC_FIELD ww(&regs[VA], vm_wide(&f->cls->statics[f->offset])); NEXT(2); }
    case OP_SPUT: case OP_SPUT_OBJECT: case OP_SPUT_BOOLEAN: case OP_SPUT_BYTE: case OP_SPUT_CHAR: case OP_SPUT_SHORT:
        { STATIC_FIELD f->cls->statics[f->offset] = regs[VA]; NEXT(2); }
    case OP_SPUT_WIDE: { STATIC_FIELD f->cls->statics[f->offset] = regs[VA]; f->cls->statics[f->offset + 1] = regs[VA + 1]; NEXT(2); }

    /* invoke */
    case OP_INVOKE_VIRTUAL: case OP_INVOKE_SUPER: case OP_INVOKE_DIRECT: case OP_INVOKE_STATIC: case OP_INVOKE_INTERFACE:
    case OP_INVOKE_VIRTUAL_RANGE: case OP_INVOKE_SUPER_RANGE: case OP_INVOKE_DIRECT_RANGE: case OP_INVOKE_STATIC_RANGE:
    case OP_INVOKE_INTERFACE_RANGE: {
        int range = OPCODE >= OP_INVOKE_VIRTUAL_RANGE;
        enum invoke_kind kind = OPCODE - (range ? OP_INVOKE_VIRTUAL_RANGE : OP_INVOKE_VIRTUAL);
        uint32_t count = range ? VA : NB;
        uint32_t argv[count ? count : 1];
        argv[0] = 0;
        if (range) {
            for (uint32_t i = 0; i < count; i++) argv[i] = regs[pc[2] + i];
        } else {
            uint32_t list[5];
            argument_registers(pc, list);
            for (uint32_t i = 0; i < count; i++) argv[i] = regs[list[i]];
        }
        Method *target = vm_resolve_method(t, dex, pc[1]);
        if (target) target = select_target(t, m, target, kind, argv[0]);
        if (!target) goto exception;
        SAFEPOINT();
        result = vm_invoke(t, target, argv);
        if (t->exception) goto exception;
        NEXT(3);
    }

    /* unary */
    case OP_NEG_INT: regs[NA] = (uint32_t)(-(int32_t)regs[NB]); NEXT(1);
    case OP_NOT_INT: regs[NA] = ~regs[NB]; NEXT(1);
    case OP_NEG_LONG: ww(&regs[NA], (uint64_t)(-(int64_t)rw(&regs[NB]))); NEXT(1);
    case OP_NOT_LONG: ww(&regs[NA], ~rw(&regs[NB])); NEXT(1);
    case OP_NEG_FLOAT: regs[NA] = f2u(-u2f(regs[NB])); NEXT(1);
    case OP_NEG_DOUBLE: ww(&regs[NA], d2u(-u2d(rw(&regs[NB])))); NEXT(1);
    case OP_INT_TO_LONG: ww(&regs[NA], (uint64_t)(int64_t)(int32_t)regs[NB]); NEXT(1);
    case OP_INT_TO_FLOAT: regs[NA] = f2u((float)(int32_t)regs[NB]); NEXT(1);
    case OP_INT_TO_DOUBLE: ww(&regs[NA], d2u((double)(int32_t)regs[NB])); NEXT(1);
    case OP_LONG_TO_INT: regs[NA] = (uint32_t)rw(&regs[NB]); NEXT(1);
    case OP_LONG_TO_FLOAT: regs[NA] = f2u((float)(int64_t)rw(&regs[NB])); NEXT(1);
    case OP_LONG_TO_DOUBLE: ww(&regs[NA], d2u((double)(int64_t)rw(&regs[NB]))); NEXT(1);
    case OP_FLOAT_TO_INT: regs[NA] = (uint32_t)f2i(u2f(regs[NB])); NEXT(1);
    case OP_FLOAT_TO_LONG: ww(&regs[NA], (uint64_t)f2l(u2f(regs[NB]))); NEXT(1);
    case OP_FLOAT_TO_DOUBLE: ww(&regs[NA], d2u((double)u2f(regs[NB]))); NEXT(1);
    case OP_DOUBLE_TO_INT: regs[NA] = (uint32_t)d2i(u2d(rw(&regs[NB]))); NEXT(1);
    case OP_DOUBLE_TO_LONG: ww(&regs[NA], (uint64_t)d2l(u2d(rw(&regs[NB])))); NEXT(1);
    case OP_DOUBLE_TO_FLOAT: regs[NA] = f2u((float)u2d(rw(&regs[NB]))); NEXT(1);
    case OP_INT_TO_BYTE: regs[NA] = (uint32_t)(int32_t)(int8_t)regs[NB]; NEXT(1);
    case OP_INT_TO_CHAR: regs[NA] = (uint16_t)regs[NB]; NEXT(1);
    case OP_INT_TO_SHORT: regs[NA] = (uint32_t)(int32_t)(int16_t)regs[NB]; NEXT(1);

    /* Binary operations. The operation is a constant in each case, so binary_op folds to one. */
#define THREE_REGISTERS(k) case OP_ADD_INT + (k): if (!binary_op(regs, k, VA, pc[1] & 0xff, pc[1] >> 8)) goto divide_by_zero; NEXT(2);
#define TWO_ADDRESS(k) case OP_ADD_INT_2ADDR + (k): if (!binary_op(regs, k, NA, NA, NB)) goto divide_by_zero; NEXT(1);
    EACH_BINARY_OP(THREE_REGISTERS)
    EACH_BINARY_OP(TWO_ADDRESS)
#define LIT16(k) case OP_ADD_INT_LIT16 + (k): if (!literal_op(k, regs[NB], S16(1), &regs[NA])) goto divide_by_zero; NEXT(2);
#define LIT8(k) case OP_ADD_INT_LIT8 + (k): if (!literal_op(k, regs[pc[1] & 0xff], (int8_t)(pc[1] >> 8), &regs[VA])) goto divide_by_zero; NEXT(2);
    EACH_LITERAL_OP(LIT16)
    EACH_LITERAL_OP(LIT8) LIT8(ARITH_SHL) LIT8(ARITH_SHR) LIT8(ARITH_USHR)

    default: {
        char msg[64];
        snprintf(msg, sizeof msg, "opcode 0x%02x in %s", OPCODE, m->sig);
        THROW_NEW("Ljava/lang/UnsupportedOperationException;", msg);
    }
    }

divide_by_zero:
    vm_throw(t, "Ljava/lang/ArithmeticException;", "divide by zero");

exception: {
        Ref er = t->exception;
        Object *eo = vm_obj(vm, er);
        int32_t h = eo && !vm_thread_stopping(t) ? find_handler(t, m, (uint32_t)(pc - insns), eo) : -1;
        if (h >= 0) {
            caught = er;
            t->exception = 0;
            pc = insns + h;
            goto next;
        }
        t->sp = frame_base;
        t->depth--;
        return 0;
    }

done:
    t->sp = frame_base;
    t->depth--;
    return result;

#undef OPCODE
#undef VA
#undef NA
#undef NB
#undef S16
#undef S32
#undef NEXT
#undef THROW_NEW
#undef NULLCHK
#undef SAFEPOINT
#undef BRANCH
#undef IF2
#undef IFZ
#undef ARRAY_ACCESS
#undef INSTANCE_FIELD
#undef STATIC_FIELD
#undef THREE_REGISTERS
#undef TWO_ADDRESS
#undef LIT16
#undef LIT8
}

uint64_t vm_invoke(Thread *t, Method *m, uint32_t *args)
{
    vm_enter(t);
    uint64_t result = invoke_locked(t, m, args);
    vm_leave(t);
    return result;
}
