/* bionic compatibility shim: locales, strtold, and wide / multibyte characters (UTF-8 only,
 * stateless). Mostly pulled in by libc++. */
#define _DARWIN_C_SOURCE
#include "../linux.h"
#include "../shim.h"

#include <locale.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

#define WEOF_BIONIC 0xffffffffu

/* ---- locales ---- */

static int darwin_category(int linux_category)
{
    switch (linux_category) {
    case 0: return LC_CTYPE;
    case 1: return LC_NUMERIC;
    case 2: return LC_TIME;
    case 3: return LC_COLLATE;
    case 4: return LC_MONETARY;
    case 5: return LC_MESSAGES;
    default: return LC_ALL;
    }
}

static char *shim_setlocale(int category, const char *name)
{
    return setlocale(darwin_category(category), name);
}

/* The category mask is not translated: C++ asks for LC_ALL_MASK, and a partial locale is rare. */
static locale_t shim_newlocale(int mask, const char *name, locale_t base)
{
    (void)mask;
    return newlocale(LC_ALL_MASK, name && *name ? name : "C", base);
}

/* ---- strtold ---- */

/* long double is IEEE binary128 in Android's AArch64 ABI and a plain double on Darwin: widen a double
 * into q0 for the strtold family. */
static void dbl_to_quad(double d, uint64_t *lo, uint64_t *hi)
{
    uint64_t b;
    memcpy(&b, &d, sizeof b);
    uint64_t sign = b >> 63, exp = (b >> 52) & 0x7ff, frac = b & 0xfffffffffffffull;
    uint64_t qexp, mhi, mlo;
    if (exp == 0 && frac == 0) {
        qexp = mhi = mlo = 0;
    } else if (exp == 0x7ff) {
        qexp = 0x7fff;
        mhi = frac >> 4;
        mlo = frac << 60;
    } else if (exp == 0) { /* subnormal double: normalize */
        int shift = __builtin_clzll(frac) - 11;
        frac = (frac << shift) & 0xfffffffffffffull;
        qexp = 16383 - 1022 - shift;
        mhi = frac >> 4;
        mlo = frac << 60;
    } else {
        qexp = exp - 1023 + 16383;
        mhi = frac >> 4;
        mlo = frac << 60;
    }
    *hi = sign << 63 | qexp << 48 | mhi;
    *lo = mlo;
}

#define RETURN_QUAD(d)                                                    \
    do {                                                                  \
        uint64_t lo_, hi_;                                                \
        dbl_to_quad((d), &lo_, &hi_);                                     \
        __asm__ volatile("fmov d0, %0\n\tmov v0.d[1], %1" ::"r"(lo_), "r"(hi_) : "v0"); \
    } while (0)

static void shim_strtold(const char *s, char **end) { RETURN_QUAD(strtod(s, end)); }
static void shim_strtold_l(const char *s, char **end, locale_t l) { RETURN_QUAD(strtod_l(s, end, l)); }
static void shim_wcstold(const wchar_t *s, wchar_t **end) { RETURN_QUAD(wcstod(s, end)); }

/* ---- wide / multibyte characters: UTF-8, no shift state ---- */

#define MB_ERR ((size_t)-1)
#define MB_INCOMPLETE ((size_t)-2)

static size_t illegal_sequence(void)
{
    hr_set_errno(L_EILSEQ);
    return MB_ERR;
}

static int is_code_point(uint32_t cp)
{
    return cp <= 0x10ffff && (cp < 0xd800 || cp >= 0xe000);
}

/* Reads one UTF-8 sequence of at most n bytes: its length, MB_ERR or MB_INCOMPLETE. */
static size_t decode(uint32_t *out, const unsigned char *s, size_t n)
{
    if (n == 0)
        return MB_INCOMPLETE;
    unsigned c = s[0];
    size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (!len)
        return illegal_sequence();
    if (n < len)
        return MB_INCOMPLETE;
    uint32_t cp = len == 1 ? c : c & (0xffu >> (len + 1));
    for (size_t i = 1; i < len; i++) {
        if ((s[i] & 0xc0) != 0x80)
            return illegal_sequence();
        cp = cp << 6 | (s[i] & 0x3f);
    }
    if (!is_code_point(cp))
        return illegal_sequence();
    *out = cp;
    return len;
}

static size_t encode(char *out, uint32_t cp)
{
    if (!is_code_point(cp))
        return illegal_sequence();
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xc0 | cp >> 6);
        out[1] = (char)(0x80 | (cp & 0x3f));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xe0 | cp >> 12);
        out[1] = (char)(0x80 | (cp >> 6 & 0x3f));
        out[2] = (char)(0x80 | (cp & 0x3f));
        return 3;
    }
    out[0] = (char)(0xf0 | cp >> 18);
    out[1] = (char)(0x80 | (cp >> 12 & 0x3f));
    out[2] = (char)(0x80 | (cp >> 6 & 0x3f));
    out[3] = (char)(0x80 | (cp & 0x3f));
    return 4;
}

static size_t shim_mbrtowc(wchar_t *pwc, const char *s, size_t n, void *ps)
{
    (void)ps;
    if (!s)
        return 0;
    uint32_t cp;
    size_t r = decode(&cp, (const unsigned char *)s, n);
    if (r == MB_ERR || r == MB_INCOMPLETE)
        return r;
    if (pwc) *pwc = (wchar_t)cp;
    return cp ? r : 0;
}

static int shim_mbtowc(wchar_t *pwc, const char *s, size_t n)
{
    if (!s)
        return 0;
    size_t r = shim_mbrtowc(pwc, s, n, NULL);
    return r == MB_ERR || r == MB_INCOMPLETE ? -1 : (int)r;
}

static size_t shim_mbrlen(const char *s, size_t n, void *ps) { return shim_mbrtowc(NULL, s, n, ps); }

static size_t shim_wcrtomb(char *s, wchar_t wc, void *ps)
{
    (void)ps;
    char tmp[4];
    return s ? encode(s, (uint32_t)wc) : encode(tmp, (uint32_t)wc) == MB_ERR ? MB_ERR : 1;
}

static uint32_t shim_btowc(int c) { return c >= 0 && c < 0x80 ? (uint32_t)c : WEOF_BIONIC; }
static int shim_wctob(uint32_t wc) { return wc < 0x80 ? (int)wc : -1; }
static size_t shim_mb_cur_max(void) { return 4; }

static size_t shim_mbsnrtowcs(wchar_t *dst, const char **src, size_t nms, size_t len, void *ps)
{
    (void)ps;
    const unsigned char *p = (const unsigned char *)*src;
    size_t count = 0;
    while (nms > 0 && (!dst || count < len)) {
        uint32_t cp;
        size_t r = decode(&cp, p, nms);
        if (r == MB_ERR)
            return MB_ERR;
        if (r == MB_INCOMPLETE)
            break;
        if (dst) dst[count] = (wchar_t)cp;
        if (cp == 0) {
            if (dst) *src = NULL;
            return count;
        }
        p += r;
        nms -= r;
        count++;
    }
    if (dst) *src = (const char *)p;
    return count;
}

static size_t shim_mbsrtowcs(wchar_t *dst, const char **src, size_t len, void *ps)
{
    return shim_mbsnrtowcs(dst, src, strlen(*src) + 1, len, ps);
}

static size_t shim_wcsnrtombs(char *dst, const wchar_t **src, size_t nwc, size_t len, void *ps)
{
    (void)ps;
    const wchar_t *p = *src;
    size_t count = 0;
    while (nwc > 0) {
        char tmp[4];
        size_t r = encode(tmp, (uint32_t)*p);
        if (r == MB_ERR)
            return MB_ERR;
        if (dst && count + r > len)
            break;
        if (dst) memcpy(dst + count, tmp, r);
        if (*p == 0) {
            if (dst) *src = NULL;
            return count;
        }
        count += r;
        p++;
        nwc--;
    }
    if (dst) *src = p;
    return count;
}

#define E HR_SHIM
const struct hr_shim_entry hr_shim_locale[] = {
    E("setlocale", shim_setlocale),
    E("newlocale", shim_newlocale),
    E("uselocale", uselocale),
    E("freelocale", freelocale),
    E("localeconv", localeconv),
    E("strcoll_l", strcoll_l),
    E("strxfrm_l", strxfrm_l),
    E("wcscoll_l", wcscoll_l),
    E("wcsxfrm_l", wcsxfrm_l),
    E("strftime_l", strftime_l),
    E("strtoll_l", strtoll_l),
    E("strtoull_l", strtoull_l),
    E("strtold", shim_strtold),
    E("strtold_l", shim_strtold_l),
    E("wcstold", shim_wcstold),
    E("iswlower_l", iswlower_l),
    E("iswupper_l", iswupper_l),
    E("iswspace_l", iswspace_l),
    E("iswprint_l", iswprint_l),
    E("iswblank_l", iswblank_l),
    E("iswcntrl_l", iswcntrl_l),
    E("iswalpha_l", iswalpha_l),
    E("iswdigit_l", iswdigit_l),
    E("iswpunct_l", iswpunct_l),
    E("iswxdigit_l", iswxdigit_l),
    E("towupper_l", towupper_l),
    E("towlower_l", towlower_l),
    E("wcslen", wcslen),
    E("wmemchr", wmemchr),
    E("wmemcmp", wmemcmp),
    E("wcstol", wcstol),
    E("wcstoul", wcstoul),
    E("wcstoll", wcstoll),
    E("wcstoull", wcstoull),
    E("wcstof", wcstof),
    E("wcstod", wcstod),
    E("mbrtowc", shim_mbrtowc),
    E("mbtowc", shim_mbtowc),
    E("mbrlen", shim_mbrlen),
    E("wcrtomb", shim_wcrtomb),
    E("btowc", shim_btowc),
    E("wctob", shim_wctob),
    E("__ctype_get_mb_cur_max", shim_mb_cur_max),
    E("mbsrtowcs", shim_mbsrtowcs),
    E("mbsnrtowcs", shim_mbsnrtowcs),
    E("wcsnrtombs", shim_wcsnrtombs),
};
#undef E
const size_t hr_shim_locale_count = sizeof hr_shim_locale / sizeof hr_shim_locale[0];
