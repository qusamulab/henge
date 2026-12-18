/* java.lang.String operations, constructors and formatting. */
#include "natives.h"

#include <stdio.h>
#include <stdlib.h>

NATIVE(string_hash_code) { return vm_string_hash(obj(t, a[0])); }

static uint64_t string_ref(Thread *t, const uint16_t *chars, uint32_t n) { return vm_new_string_utf16(t, chars, n); }

static int sioobe(Thread *t, int idx, uint32_t len)
{
    char msg[80];
    snprintf(msg, sizeof msg, "index=%d length=%u", idx, len);
    vm_throw(t, "Ljava/lang/StringIndexOutOfBoundsException;", msg);
    return 0;
}

NATIVE(string_length) { UNUSED; return obj(t, a[0])->length; }
NATIVE(string_is_empty) { return obj(t, a[0])->length == 0; }

NATIVE(string_char_at)
{
    Object *s = obj(t, a[0]);
    if (a[1] >= s->length) return sioobe(t, (int)a[1], s->length);
    return s->u.chars[a[1]];
}

NATIVE(string_substring1)
{
    Object *s = obj(t, a[0]);
    if ((int32_t)a[1] < 0 || a[1] > s->length) return sioobe(t, (int)a[1], s->length);
    return string_ref(t, s->u.chars + a[1], s->length - a[1]);
}

NATIVE(string_substring2)
{
    Object *s = obj(t, a[0]);
    int32_t b = (int32_t)a[1], e = (int32_t)a[2];
    if (b < 0 || e > (int32_t)s->length || b > e) return sioobe(t, b < 0 ? b : e, s->length);
    return string_ref(t, s->u.chars + b, (uint32_t)(e - b));
}

static int index_of_char(Object *s, uint32_t ch, int32_t from)
{
    if (from < 0) from = 0;
    for (uint32_t i = (uint32_t)from; i < s->length; i++)
        if (s->u.chars[i] == ch) return (int)i;
    return -1;
}

NATIVE(string_index_of_c) { return (uint32_t)index_of_char(obj(t, a[0]), a[1], 0); }
NATIVE(string_index_of_c_from) { return (uint32_t)index_of_char(obj(t, a[0]), a[1], (int32_t)a[2]); }

static int index_of_str(Object *s, Object *n, int32_t from)
{
    if (from < 0) from = 0;
    if (n->length == 0) return (uint32_t)from <= s->length ? from : (int)s->length;
    for (uint32_t i = (uint32_t)from; i + n->length <= s->length; i++)
        if (memcmp(s->u.chars + i, n->u.chars, (size_t)n->length * 2) == 0) return (int)i;
    return -1;
}

NATIVE(string_index_of_s) { if (!a[1]) return npe(t); return (uint32_t)index_of_str(obj(t, a[0]), obj(t, a[1]), 0); }
NATIVE(string_index_of_s_from) { if (!a[1]) return npe(t); return (uint32_t)index_of_str(obj(t, a[0]), obj(t, a[1]), (int32_t)a[2]); }

NATIVE(string_last_index_of_c)
{
    Object *s = obj(t, a[0]);
    for (int i = (int)s->length - 1; i >= 0; i--) if (s->u.chars[i] == a[1]) return (uint32_t)i;
    return (uint32_t)-1;
}

NATIVE(string_last_index_of_c_from)
{
    Object *s = obj(t, a[0]);
    int from = (int32_t)a[2];
    if (from >= (int)s->length) from = (int)s->length - 1;
    for (int i = from; i >= 0; i--) if (s->u.chars[i] == a[1]) return (uint32_t)i;
    return (uint32_t)-1;
}

NATIVE(string_last_index_of_s)
{
    if (!a[1]) return npe(t);
    Object *s = obj(t, a[0]), *n = obj(t, a[1]);
    for (int i = (int)s->length - (int)n->length; i >= 0; i--)
        if (memcmp(s->u.chars + i, n->u.chars, (size_t)n->length * 2) == 0) return (uint32_t)i;
    return (uint32_t)-1;
}

static int str_equal(Object *x, Object *y)
{
    return x->length == y->length && memcmp(x->u.chars, y->u.chars, (size_t)x->length * 2) == 0;
}

NATIVE(string_equals)
{
    if (!a[1]) return 0;
    Object *o = obj(t, a[1]);
    return o->kind == OBJ_STRING && str_equal(obj(t, a[0]), o);
}

static uint16_t fold(uint16_t c) { return c >= 'A' && c <= 'Z' ? (uint16_t)(c + 32) : c; }

NATIVE(string_equals_ignore_case)
{
    if (!a[1]) return 0;
    Object *x = obj(t, a[0]), *y = obj(t, a[1]);
    if (x->length != y->length) return 0;
    for (uint32_t i = 0; i < x->length; i++) if (fold(x->u.chars[i]) != fold(y->u.chars[i])) return 0;
    return 1;
}

NATIVE(string_compare_to)
{
    if (!a[1]) return npe(t);
    Object *x = obj(t, a[0]), *y = obj(t, a[1]);
    uint32_t n = x->length < y->length ? x->length : y->length;
    for (uint32_t i = 0; i < n; i++)
        if (x->u.chars[i] != y->u.chars[i]) return (uint32_t)((int)x->u.chars[i] - (int)y->u.chars[i]);
    return (uint32_t)((int)x->length - (int)y->length);
}

NATIVE(string_compare_to_ic)
{
    if (!a[1]) return npe(t);
    Object *x = obj(t, a[0]), *y = obj(t, a[1]);
    uint32_t n = x->length < y->length ? x->length : y->length;
    for (uint32_t i = 0; i < n; i++)
        if (fold(x->u.chars[i]) != fold(y->u.chars[i])) return (uint32_t)((int)fold(x->u.chars[i]) - (int)fold(y->u.chars[i]));
    return (uint32_t)((int)x->length - (int)y->length);
}

static int starts_at(Object *s, Object *p, int32_t off)
{
    if (off < 0 || (uint32_t)off + p->length > s->length) return 0;
    return memcmp(s->u.chars + off, p->u.chars, (size_t)p->length * 2) == 0;
}

NATIVE(string_starts_with) { if (!a[1]) return npe(t); return starts_at(obj(t, a[0]), obj(t, a[1]), 0); }
NATIVE(string_starts_with_off) { if (!a[1]) return npe(t); return starts_at(obj(t, a[0]), obj(t, a[1]), (int32_t)a[2]); }

NATIVE(string_ends_with)
{
    if (!a[1]) return npe(t);
    Object *s = obj(t, a[0]), *p = obj(t, a[1]);
    return s->length >= p->length && starts_at(s, p, (int32_t)(s->length - p->length));
}

NATIVE(string_replace_c)
{
    Object *s = obj(t, a[0]);
    uint16_t *buf = malloc((size_t)s->length * 2 + 2);
    for (uint32_t i = 0; i < s->length; i++) buf[i] = s->u.chars[i] == a[1] ? (uint16_t)a[2] : s->u.chars[i];
    Ref r = vm_new_string_utf16(t, buf, s->length);
    free(buf);
    return r;
}

NATIVE(string_replace_s)
{
    if (!a[1] || !a[2]) return npe(t);
    /* a[1], a[2] are CharSequence: only String arguments are supported natively */
    Object *s = obj(t, a[0]), *f = obj(t, a[1]), *r = obj(t, a[2]);
    if (f->kind != OBJ_STRING || r->kind != OBJ_STRING) { vm_throw(t, "Ljava/lang/UnsupportedOperationException;", "replace(CharSequence)"); return 0; }
    if (f->length == 0) return a[0];
    uint16_t *buf = malloc(((size_t)s->length * (r->length > f->length ? r->length : 1) + 1) * 2 + 8);
    uint32_t n = 0;
    for (uint32_t i = 0; i < s->length;) {
        if (starts_at(s, f, (int32_t)i)) {
            memcpy(buf + n, r->u.chars, (size_t)r->length * 2);
            n += r->length;
            i += f->length;
        } else {
            buf[n++] = s->u.chars[i++];
        }
    }
    Ref res = vm_new_string_utf16(t, buf, n);
    free(buf);
    return res;
}

NATIVE(string_trim)
{
    Object *s = obj(t, a[0]);
    uint32_t b = 0, e = s->length;
    while (b < e && s->u.chars[b] <= ' ') b++;
    while (e > b && s->u.chars[e - 1] <= ' ') e--;
    if (b == 0 && e == s->length) return a[0];
    return string_ref(t, s->u.chars + b, e - b);
}

static uint64_t map_case(Thread *t, Ref r, int upper)
{
    Object *s = obj(t, r);
    uint16_t *buf = malloc((size_t)s->length * 2 + 2);
    for (uint32_t i = 0; i < s->length; i++) {
        uint16_t c = s->u.chars[i];
        buf[i] = upper ? (c >= 'a' && c <= 'z' ? (uint16_t)(c - 32) : c) : fold(c);
    }
    Ref res = vm_new_string_utf16(t, buf, s->length);
    free(buf);
    return res;
}

NATIVE(string_to_lower) { return map_case(t, a[0], 0); }
NATIVE(string_to_upper) { return map_case(t, a[0], 1); }

NATIVE(string_concat)
{
    if (!a[1]) return npe(t);
    Object *x = obj(t, a[0]), *y = obj(t, a[1]);
    uint16_t *buf = malloc(((size_t)x->length + y->length) * 2 + 2);
    memcpy(buf, x->u.chars, (size_t)x->length * 2);
    memcpy(buf + x->length, y->u.chars, (size_t)y->length * 2);
    Ref r = vm_new_string_utf16(t, buf, x->length + y->length);
    free(buf);
    return r;
}

NATIVE(string_intern) { return vm_intern_string(t, a[0]); }
NATIVE(string_to_string) { UNUSED; return a[0]; }

NATIVE(string_to_char_array)
{
    Object *s = obj(t, a[0]);
    Class *ac = vm_array_class(t->vm, "[C");
    Ref r = vm_new_array(t, ac, s->length);
    if (t->exception) return 0;
    memcpy(obj(t, r)->u.bytes, obj(t, a[0])->u.chars, (size_t)s->length * 2);
    return r;
}

NATIVE(string_get_chars)
{
    Object *s = obj(t, a[0]);
    int32_t sb = (int32_t)a[1], se = (int32_t)a[2], db = (int32_t)a[4];
    if (!a[3]) return npe(t);
    Object *d = obj(t, a[3]);
    if (sb < 0 || se > (int32_t)s->length || sb > se || db < 0 || (uint32_t)(db + (se - sb)) > d->length)
        return sioobe(t, sb, s->length);
    memcpy((uint16_t *)d->u.bytes + db, s->u.chars + sb, (size_t)(se - sb) * 2);
    return 0;
}

NATIVE(string_get_bytes)
{
    char *u = vm_string_utf8(t->vm, a[0]);
    size_t n = strlen(u);
    Ref r = vm_new_array(t, vm_array_class(t->vm, "[B"), (uint32_t)n);
    if (!t->exception) memcpy(obj(t, r)->u.bytes, u, n);
    free(u);
    return r;
}

NATIVE(string_value_of_obj)
{
    if (!a[0]) return vm_new_string_utf8(t, "null");
    Object *o = obj(t, a[0]);
    if (o->kind == OBJ_STRING) return a[0];
    Method *m = vm_lookup_virtual(o->cls, t->vm->sig_to_string);
    if (!m) return vm_new_string_utf8(t, "?");
    return vm_invoke(t, m, (uint32_t[]){a[0]});
}

NATIVE(string_value_of_chars)
{
    if (!a[0]) return npe(t);
    Object *c = obj(t, a[0]);
    return string_ref(t, (const uint16_t *)c->u.bytes, c->length);
}

/* constructors replace the placeholder String the VM allocated for `new-instance` */
NATIVE(string_init_empty) { vm_string_set(t->vm, a[0], NULL, 0); return 0; }

NATIVE(string_init_chars)
{
    if (!a[1]) return npe(t);
    Object *c = obj(t, a[1]);
    vm_string_set(t->vm, a[0], (const uint16_t *)c->u.bytes, c->length);
    return 0;
}

NATIVE(string_init_chars_range)
{
    if (!a[1]) return npe(t);
    Object *c = obj(t, a[1]);
    int32_t off = (int32_t)a[2], n = (int32_t)a[3];
    if (off < 0 || n < 0 || (uint32_t)(off + n) > c->length) return sioobe(t, off, c->length);
    vm_string_set(t->vm, a[0], (const uint16_t *)c->u.bytes + off, (uint32_t)n);
    return 0;
}

NATIVE(string_init_string)
{
    if (!a[1]) return npe(t);
    Object *s = obj(t, a[1]);
    vm_string_set(t->vm, a[0], s->u.chars, s->length);
    return 0;
}

static uint64_t init_from_bytes(Thread *t, Ref self, Ref bytes, int32_t off, int32_t n)
{
    Object *b = obj(t, bytes);
    if (off < 0 || n < 0 || (uint32_t)(off + n) > b->length) return sioobe(t, off, b->length);
    char *tmp = malloc((size_t)n + 1);
    memcpy(tmp, b->u.bytes + off, (size_t)n);
    tmp[n] = 0;
    Ref s = vm_new_string_utf8(t, tmp);
    free(tmp);
    Object *so = obj(t, s);
    vm_string_set(t->vm, self, so->u.chars, so->length);
    return 0;
}

NATIVE(string_init_bytes) { if (!a[1]) return npe(t); return init_from_bytes(t, a[0], a[1], 0, (int32_t)obj(t, a[1])->length); }
NATIVE(string_init_bytes_range) { if (!a[1]) return npe(t); return init_from_bytes(t, a[0], a[1], (int32_t)a[2], (int32_t)a[3]); }

/* String.format: %d %i %s %f %x %X %c %b %n %% with flags, width and precision */
static double box_double(Thread *t, Ref r, int *ok)
{
    Object *o = obj(t, r);
    *ok = 1;
    if (!o) { *ok = 0; return 0; }
    const char *n = o->cls->name;
    if (!strcmp(n, "Ljava/lang/Double;")) return u2d(o->u.words);
    if (!strcmp(n, "Ljava/lang/Float;")) return (double)u2f(o->u.words[0]);
    if (!strcmp(n, "Ljava/lang/Integer;") || !strcmp(n, "Ljava/lang/Short;") || !strcmp(n, "Ljava/lang/Byte;")) return (double)(int32_t)o->u.words[0];
    if (!strcmp(n, "Ljava/lang/Long;")) return (double)(int64_t)vm_wide(o->u.words);
    *ok = 0;
    return 0;
}

static int64_t box_long(Thread *t, Ref r, int *ok)
{
    Object *o = obj(t, r);
    *ok = 1;
    if (!o) { *ok = 0; return 0; }
    const char *n = o->cls->name;
    if (!strcmp(n, "Ljava/lang/Long;")) return (int64_t)vm_wide(o->u.words);
    if (!strcmp(n, "Ljava/lang/Integer;") || !strcmp(n, "Ljava/lang/Short;") || !strcmp(n, "Ljava/lang/Byte;")) return (int32_t)o->u.words[0];
    if (!strcmp(n, "Ljava/lang/Character;")) return (int64_t)o->u.words[0];
    *ok = 0;
    return 0;
}

NATIVE(string_format)
{
    if (!a[0]) return npe(t);
    char *fmt = vm_string_utf8(t->vm, a[0]);
    Object *args = a[1] ? obj(t, a[1]) : NULL;
    uint32_t nargs = args ? args->length : 0, ai = 0;
    char out[4096];
    size_t k = 0;
    for (const char *p = fmt; *p && k < sizeof out - 64; p++) {
        if (*p != '%') { out[k++] = *p; continue; }
        char spec[32];
        size_t sl = 0;
        spec[sl++] = *p++;
        while (*p && strchr("-+ #0123456789.,", *p) && sl < 20) { if (*p != ',') spec[sl++] = *p; p++; }
        char conv = *p;
        if (!conv) break;
        if (conv == '%') { out[k++] = '%'; continue; }
        if (conv == 'n') { out[k++] = '\n'; continue; }
        Ref arg = ai < nargs ? ((uint32_t *)args->u.bytes)[ai++] : 0;
        char piece[512];
        int ok;
        if (conv == 'd' || conv == 'x' || conv == 'X' || conv == 'o') {
            int64_t v = box_long(t, arg, &ok);
            spec[sl++] = 'l'; spec[sl++] = 'l'; spec[sl++] = conv; spec[sl] = 0;
            snprintf(piece, sizeof piece, spec, (long long)v);
        } else if (conv == 'f' || conv == 'e' || conv == 'g' || conv == 'E') {
            double v = box_double(t, arg, &ok);
            spec[sl++] = conv; spec[sl] = 0;
            snprintf(piece, sizeof piece, spec, v);
        } else if (conv == 'c') {
            int64_t v = box_long(t, arg, &ok);
            snprintf(piece, sizeof piece, "%c", (int)v);
        } else if (conv == 'b') {
            Object *bo = obj(t, arg);
            snprintf(piece, sizeof piece, "%s", !bo ? "false" : (bo->cls->name[1] == 'j' && !strcmp(bo->cls->name, "Ljava/lang/Boolean;") ? (bo->u.words[0] ? "true" : "false") : "true"));
        } else { /* %s and anything else: String.valueOf(arg) */
            Ref sr = (Ref)string_value_of_obj(t, (uint32_t[]){arg});
            char *u = vm_string_utf8(t->vm, sr);
            spec[sl++] = 's'; spec[sl] = 0;
            snprintf(piece, sizeof piece, spec, u);
            free(u);
        }
        size_t n = strlen(piece);
        if (n > sizeof out - 1 - k) n = sizeof out - 1 - k; /* truncate rather than overflow */
        memcpy(out + k, piece, n);
        k += n;
    }
    out[k] = 0;
    free(fmt);
    return vm_new_string_utf8(t, out);
}

void vm_register_string_natives(VM *vm)
{
    const char *S = "Ljava/lang/String;";
    R(S, "<init>", "()V", string_init_empty);
    R(S, "<init>", "([C)V", string_init_chars);
    R(S, "<init>", "([CII)V", string_init_chars_range);
    R(S, "<init>", "(Ljava/lang/String;)V", string_init_string);
    R(S, "<init>", "([B)V", string_init_bytes);
    R(S, "<init>", "([BII)V", string_init_bytes_range);
    R(S, "length", "()I", string_length);
    R(S, "charAt", "(I)C", string_char_at);
    R(S, "isEmpty", "()Z", string_is_empty);
    R(S, "substring", "(I)Ljava/lang/String;", string_substring1);
    R(S, "substring", "(II)Ljava/lang/String;", string_substring2);
    R(S, "indexOf", "(I)I", string_index_of_c);
    R(S, "indexOf", "(II)I", string_index_of_c_from);
    R(S, "indexOf", "(Ljava/lang/String;)I", string_index_of_s);
    R(S, "indexOf", "(Ljava/lang/String;I)I", string_index_of_s_from);
    R(S, "lastIndexOf", "(I)I", string_last_index_of_c);
    R(S, "lastIndexOf", "(II)I", string_last_index_of_c_from);
    R(S, "lastIndexOf", "(Ljava/lang/String;)I", string_last_index_of_s);
    R(S, "equals", "(Ljava/lang/Object;)Z", string_equals);
    R(S, "equalsIgnoreCase", "(Ljava/lang/String;)Z", string_equals_ignore_case);
    R(S, "hashCode", "()I", string_hash_code);
    R(S, "compareTo", "(Ljava/lang/String;)I", string_compare_to);
    R(S, "compareTo", "(Ljava/lang/Object;)I", string_compare_to);
    R(S, "compareToIgnoreCase", "(Ljava/lang/String;)I", string_compare_to_ic);
    R(S, "startsWith", "(Ljava/lang/String;)Z", string_starts_with);
    R(S, "startsWith", "(Ljava/lang/String;I)Z", string_starts_with_off);
    R(S, "endsWith", "(Ljava/lang/String;)Z", string_ends_with);
    R(S, "replace", "(CC)Ljava/lang/String;", string_replace_c);
    R(S, "replace", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljava/lang/String;", string_replace_s);
    R(S, "trim", "()Ljava/lang/String;", string_trim);
    R(S, "toLowerCase", "()Ljava/lang/String;", string_to_lower);
    R(S, "toUpperCase", "()Ljava/lang/String;", string_to_upper);
    R(S, "concat", "(Ljava/lang/String;)Ljava/lang/String;", string_concat);
    R(S, "intern", "()Ljava/lang/String;", string_intern);
    R(S, "toString", "()Ljava/lang/String;", string_to_string);
    R(S, "toCharArray", "()[C", string_to_char_array);
    R(S, "getChars", "(II[CI)V", string_get_chars);
    R(S, "getBytes", "()[B", string_get_bytes);
    R(S, "valueOf", "(Ljava/lang/Object;)Ljava/lang/String;", string_value_of_obj);
    R(S, "valueOf", "([C)Ljava/lang/String;", string_value_of_chars);
    R(S, "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", string_format);
}
