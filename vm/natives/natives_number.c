/* Float, Double and Math. */
#include "natives.h"

#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static size_t shortest(double d, int is_float, char *digits, int *exp10)
{
    char buf[48];
    for (int p = 0; p < 17; p++) {
        snprintf(buf, sizeof buf, "%.*e", p, d);
        if (is_float ? (strtof(buf, NULL) == (float)d) : (strtod(buf, NULL) == d)) break;
    }
    /* buf = d.ddde[+-]xx */
    char *e = strchr(buf, 'e');
    *exp10 = atoi(e + 1);
    size_t n = 0;
    for (char *c = buf; c < e; c++) if (*c >= '0' && *c <= '9') digits[n++] = *c;
    while (n > 1 && digits[n - 1] == '0') n--;
    digits[n] = 0;
    return n;
}

static void format_floating(double d, int is_float, char *out, size_t cap)
{
    if (d != d) { snprintf(out, cap, "NaN"); return; }
    if (isinf(d)) { snprintf(out, cap, d > 0 ? "Infinity" : "-Infinity"); return; }
    if (d == 0) { snprintf(out, cap, signbit(d) ? "-0.0" : "0.0"); return; }
    char digits[32];
    int e;
    size_t n = shortest(fabs(d), is_float, digits, &e);
    char *o = out;
    if (d < 0) *o++ = '-';
    if (e >= -3 && e < 7) {
        if (e < 0) {
            *o++ = '0'; *o++ = '.';
            for (int i = 0; i < -e - 1; i++) *o++ = '0';
            for (size_t i = 0; i < n; i++) *o++ = digits[i];
        } else {
            for (int i = 0; i <= e; i++) *o++ = (size_t)i < n ? digits[i] : '0';
            *o++ = '.';
            if ((size_t)e + 1 < n) for (size_t i = (size_t)e + 1; i < n; i++) *o++ = digits[i];
            else *o++ = '0';
        }
        *o = 0;
    } else {
        *o++ = digits[0];
        *o++ = '.';
        if (n > 1) for (size_t i = 1; i < n; i++) *o++ = digits[i];
        else *o++ = '0';
        snprintf(o, cap - (size_t)(o - out), "E%d", e);
    }
}

NATIVE(double_to_string) { char b[64]; format_floating(u2d(a), 0, b, sizeof b); return vm_new_string_utf8(t, b); }
NATIVE(float_to_string) { char b[64]; format_floating((double)u2f(a[0]), 1, b, sizeof b); return vm_new_string_utf8(t, b); }
NATIVE(double_to_raw_bits) { UNUSED; return vm_wide(a); }
NATIVE(double_from_bits) { UNUSED; return vm_wide(a); }
NATIVE(float_to_raw_bits) { UNUSED; return a[0]; }
NATIVE(float_from_bits) { UNUSED; return a[0]; }

NATIVE(double_parse)
{
    if (!a[0]) return npe(t);
    char *s = vm_string_utf8(t->vm, a[0]);
    char *end;
    double d = strtod(s, &end);
    int bad = end == s || *end;
    if (bad) vm_throw(t, "Ljava/lang/NumberFormatException;", s);
    free(s);
    return bad ? 0 : d2u(d);
}

NATIVE(float_parse)
{
    uint64_t r = double_parse(t, a);
    if (t->exception) return 0;
    double d; memcpy(&d, &r, 8);
    return f2u((float)d);
}

/* ---- Math ---- */

#define MATH1(fn, cfn) NATIVE(fn) { UNUSED; return d2u(cfn(u2d(a))); }
#define MATH2(fn, cfn) NATIVE(fn) { UNUSED; return d2u(cfn(u2d(a), u2d(a + 2))); }
MATH1(math_sin, sin) MATH1(math_cos, cos) MATH1(math_tan, tan) MATH1(math_asin, asin) MATH1(math_acos, acos)
MATH1(math_atan, atan) MATH1(math_sqrt, sqrt) MATH1(math_exp, exp) MATH1(math_log, log) MATH1(math_log10, log10)
MATH1(math_floor, floor) MATH1(math_ceil, ceil) MATH1(math_rint, rint) MATH1(math_cbrt, cbrt) MATH1(math_sinh, sinh)
MATH1(math_cosh, cosh) MATH1(math_tanh, tanh)
MATH2(math_atan2, atan2) MATH2(math_pow, pow) MATH2(math_hypot, hypot)

void vm_register_number_natives(VM *vm)
{
    R("Ljava/lang/Double;", "toString", "(D)Ljava/lang/String;", double_to_string);
    R("Ljava/lang/Double;", "doubleToRawLongBits", "(D)J", double_to_raw_bits);
    R("Ljava/lang/Double;", "longBitsToDouble", "(J)D", double_from_bits);
    R("Ljava/lang/Double;", "parseDouble", "(Ljava/lang/String;)D", double_parse);
    R("Ljava/lang/Float;", "toString", "(F)Ljava/lang/String;", float_to_string);
    R("Ljava/lang/Float;", "floatToRawIntBits", "(F)I", float_to_raw_bits);
    R("Ljava/lang/Float;", "intBitsToFloat", "(I)F", float_from_bits);
    R("Ljava/lang/Float;", "parseFloat", "(Ljava/lang/String;)F", float_parse);
#define M(name, fn) R("Ljava/lang/Math;", name, "(D)D", fn)
    M("sin", math_sin); M("cos", math_cos); M("tan", math_tan); M("asin", math_asin); M("acos", math_acos);
    M("atan", math_atan); M("sqrt", math_sqrt); M("exp", math_exp); M("log", math_log); M("log10", math_log10);
    M("floor", math_floor); M("ceil", math_ceil); M("rint", math_rint); M("cbrt", math_cbrt); M("sinh", math_sinh);
    M("cosh", math_cosh); M("tanh", math_tanh);
    R("Ljava/lang/Math;", "atan2", "(DD)D", math_atan2);
    R("Ljava/lang/Math;", "pow", "(DD)D", math_pow);
    R("Ljava/lang/Math;", "hypot", "(DD)D", math_hypot);
}
