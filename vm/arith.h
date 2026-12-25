/* Dalvik arithmetic, shared by every instruction encoding (three registers, two address, literal).
 * Overflow wraps, shift distances are masked, and MIN_VALUE / -1 does not trap. */
#ifndef HENGE_ARITH_H
#define HENGE_ARITH_H

#include <math.h>
#include <stdint.h>

/* In opcode order: add-int is 0x90 + ARITH_ADD, shl-long is 0x9b + ARITH_SHL, ... */
enum {
    ARITH_ADD, ARITH_SUB, ARITH_MUL, ARITH_DIV, ARITH_REM, ARITH_AND, ARITH_OR, ARITH_XOR,
    ARITH_SHL, ARITH_SHR, ARITH_USHR,
};

/* These return 0 for a division by zero (ArithmeticException), leaving *r alone, and 1 otherwise. */
#define DEFINE_INTEGER_OP(name, stype, utype, bits)                                       \
    static inline __attribute__((always_inline)) int name(unsigned op, stype x, stype y, utype *r) \
    {                                                                                     \
        switch (op) {                                                                     \
        case ARITH_ADD: *r = (utype)x + (utype)y; break;                                  \
        case ARITH_SUB: *r = (utype)x - (utype)y; break;                                  \
        case ARITH_MUL: *r = (utype)x * (utype)y; break;                                  \
        case ARITH_DIV: if (!y) return 0; *r = y == -1 ? -(utype)x : (utype)(x / y); break; \
        case ARITH_REM: if (!y) return 0; *r = y == -1 ? 0 : (utype)(x % y); break;       \
        case ARITH_AND: *r = (utype)(x & y); break;                                       \
        case ARITH_OR: *r = (utype)(x | y); break;                                        \
        case ARITH_XOR: *r = (utype)(x ^ y); break;                                       \
        case ARITH_SHL: *r = (utype)x << (y & ((bits) - 1)); break;                       \
        case ARITH_SHR: *r = (utype)(x >> (y & ((bits) - 1))); break;                     \
        default: *r = (utype)x >> (y & ((bits) - 1)); break;                              \
        }                                                                                 \
        return 1;                                                                         \
    }

#define DEFINE_REAL_OP(name, type, rem)                                                   \
    static inline __attribute__((always_inline)) type name(unsigned op, type x, type y)   \
    {                                                                                     \
        switch (op) {                                                                     \
        case ARITH_ADD: return x + y;                                                     \
        case ARITH_SUB: return x - y;                                                     \
        case ARITH_MUL: return x * y;                                                     \
        case ARITH_DIV: return x / y;                                                     \
        default: return rem(x, y);                                                        \
        }                                                                                 \
    }

DEFINE_INTEGER_OP(arith_int, int32_t, uint32_t, 32)
DEFINE_INTEGER_OP(arith_long, int64_t, uint64_t, 64)
DEFINE_REAL_OP(arith_float, float, fmodf)
DEFINE_REAL_OP(arith_double, double, fmod)

/* float / double -> int / long: truncates, saturates at the type's limits, and turns NaN into 0. */
#define DEFINE_CONVERSION(name, from, to, above, below, max, min) \
    static inline to name(from x) { return x != x ? 0 : x >= (above) ? (max) : x <= (below) ? (min) : (to)x; }

DEFINE_CONVERSION(f2i, float, int32_t, 2147483648.0f, -2147483648.0f, INT32_MAX, INT32_MIN)
DEFINE_CONVERSION(d2i, double, int32_t, 2147483648.0, -2147483649.0, INT32_MAX, INT32_MIN)
DEFINE_CONVERSION(f2l, float, int64_t, 9223372036854775808.0f, -9223372036854775808.0f, INT64_MAX, INT64_MIN)
DEFINE_CONVERSION(d2l, double, int64_t, 9223372036854775808.0, -9223372036854775808.0, INT64_MAX, INT64_MIN)

#undef DEFINE_CONVERSION
#undef DEFINE_INTEGER_OP
#undef DEFINE_REAL_OP

#endif
