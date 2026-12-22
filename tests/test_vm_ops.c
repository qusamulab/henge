/* Every Dalvik arithmetic opcode in every encoding (three registers, two address, lit16, lit8),
 * on boundary operands. Expected values are computed in wider types, not the interpreter's way. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "vm/vm.h"

enum { ADD, SUB, MUL, DIV, REM, AND, OR, XOR, SHL, SHR, USHR, NOPS };
enum { DST = 0, A = 2, B = 4, REGS = 6 }; /* registers; the arguments land in v2-v5 */

static Thread *t;
static Method method;
static int failures, checks;

struct result { uint64_t bits; int threw; };

static struct result run(const uint16_t *code, uint64_t a, uint64_t b)
{
    uint32_t args[] = {(uint32_t)a, (uint32_t)(a >> 32), (uint32_t)b, (uint32_t)(b >> 32)};
    method.insns = code;
    struct result r = {vm_invoke(t, &method, args), t->exception != 0};
    if (r.threw) {
        const char *name = vm_obj(t->vm, t->exception)->cls->name;
        if (strcmp(name, "Ljava/lang/ArithmeticException;") != 0) r.threw = 2;
        r.bits = 0;
        t->exception = 0;
    }
    return r;
}

static void expect(unsigned opcode, uint64_t a, uint64_t b, struct result got, struct result want)
{
    checks++;
    if (got.bits == want.bits && got.threw == want.threw) return;
    failures++;
    printf("FAIL  opcode 0x%02x (0x%llx, 0x%llx): got 0x%llx/%d, want 0x%llx/%d\n", opcode, (unsigned long long)a,
           (unsigned long long)b, (unsigned long long)got.bits, got.threw, (unsigned long long)want.bits, want.threw);
}

/* Runs `op` both as binop vDST, vA, vB and as binop/2addr vA, vB. */
static void both(unsigned index, int wide, uint64_t a, uint64_t b, struct result want)
{
    uint16_t ret = wide ? 0x10 : 0x0f;
    uint16_t three[] = {(uint16_t)(0x90 + index), A | B << 8, ret | DST << 8};
    uint16_t two[] = {(uint16_t)((0xb0 + index) | A << 8 | B << 12), ret | A << 8};
    expect(0x90 + index, a, b, run(three, a, b), want);
    expect(0xb0 + index, a, b, run(two, a, b), want);
}

/* Java semantics on a `bits`-wide integer, evaluated in 128 bits and truncated. */
static struct result integer(int op, int64_t a, int64_t b, int bits)
{
    __int128 x = a, y = b, r = 0;
    unsigned shift = (unsigned)b & (unsigned)(bits - 1);
    uint64_t mask = bits == 64 ? ~0ull : 0xffffffffull;
    switch (op) {
    case ADD: r = x + y; break;
    case SUB: r = x - y; break;
    case MUL: r = (__int128)((unsigned __int128)x * (unsigned __int128)y); break;
    case DIV: if (!b) return (struct result){0, 1}; r = x / y; break;
    case REM: if (!b) return (struct result){0, 1}; r = x % y; break;
    case AND: r = x & y; break;
    case OR: r = x | y; break;
    case XOR: r = x ^ y; break;
    case SHL: r = (__int128)((unsigned __int128)x << shift); break;
    case SHR: r = x >> shift; break;
    default: r = ((uint64_t)a & mask) >> shift; break;
    }
    return (struct result){(uint64_t)r & mask, 0};
}

static double real(int op, double x, double y)
{
    switch (op) { case ADD: return x + y; case SUB: return x - y; case MUL: return x * y; case DIV: return x / y; default: return fmod(x, y); }
}

#define COUNT(a) (sizeof (a) / sizeof (a)[0])

int main(void)
{
    static const int32_t ints[] = {0, 1, -1, 2, -2, 7, -7, 31, 32, 33, 127, -128, 32767, -32768, 0x12345678, INT32_MAX, INT32_MIN};
    static const int64_t longs[] = {0, 1, -1, 3, -3, 63, 64, 65, INT32_MAX, INT32_MIN, 0x123456789abcdef0, INT64_MAX, INT64_MIN};
    static const double reals[] = {0.0, -0.0, 1.0, -1.5, 3.25, 1e30, -1e-30, INFINITY, -INFINITY};
    VM *vm = vm_create();
    if (!vm) { printf("FAIL  vm_create\n"); return 1; }
    t = vm_main_thread(vm);
    method = (Method){.cls = vm->cls_object, .name = "ops", .sig = "ops()V", .access = ACC_STATIC, .registers = REGS, .ins = 4};

    for (int op = 0; op < NOPS; op++) {
        for (size_t i = 0; i < COUNT(ints); i++)
            for (size_t j = 0; j < COUNT(ints); j++)
                both((unsigned)op, 0, (uint32_t)ints[i], (uint32_t)ints[j], integer(op, ints[i], ints[j], 32));
        for (size_t i = 0; i < COUNT(longs); i++)
            for (size_t j = 0; j < COUNT(longs); j++)
                both(0x0b + (unsigned)op, 1, (uint64_t)longs[i], (uint64_t)longs[j], integer(op, longs[i], longs[j], 64));
    }
    for (int op = ADD; op <= REM; op++)
        for (size_t i = 0; i < COUNT(reals); i++)
            for (size_t j = 0; j < COUNT(reals); j++) {
                double d = real(op, reals[i], reals[j]);
                float x = (float)reals[i], y = (float)reals[j], f = op == REM ? fmodf(x, y) : (float)real(op, x, y);
                if (d == d) both(0x1b + (unsigned)op, 1, d2u(reals[i]), d2u(reals[j]), (struct result){d2u(d), 0});
                if (f == f) both(0x16 + (unsigned)op, 0, f2u(x), f2u(y), (struct result){f2u(f), 0});
            }

    /* Literal forms: the second operation is reverse subtraction (literal - register). */
    for (int op = 0; op < NOPS; op++)
        for (size_t i = 0; i < COUNT(ints); i++)
            for (size_t j = 0; j < COUNT(ints); j++) {
                int32_t x = ints[i], lit = ints[j];
                struct result want = op == SUB ? integer(SUB, lit, x, 32) : integer(op, x, lit, 32);
                if (op <= XOR && lit == (int16_t)lit) {
                    uint16_t code[] = {(uint16_t)((0xd0 + op) | DST << 8 | A << 12), (uint16_t)lit, 0x0f | DST << 8};
                    expect(0xd0 + (unsigned)op, (uint32_t)x, (uint32_t)lit, run(code, (uint32_t)x, 0), want);
                }
                if (lit == (int8_t)lit) {
                    uint16_t code[] = {(uint16_t)((0xd8 + op) | DST << 8), (uint16_t)(A | (uint8_t)lit << 8), 0x0f | DST << 8};
                    expect(0xd8 + (unsigned)op, (uint32_t)x, (uint32_t)lit, run(code, (uint32_t)x, 0), want);
                }
            }
    vm_destroy(vm);
    printf("%s: test_vm_ops (%d checks, %d failures)\n", failures ? "FAIL" : "PASS", checks, failures);
    return failures != 0;
}
