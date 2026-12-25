/* String.format: %d %i %s %f %x %X %c %b %n %% with flags, width and precision. */
#include "natives.h"

#include <stdio.h>
#include <stdlib.h>

/* The number in a box; 0 for null and for other classes. */
static double box_double(Thread *t, Ref r)
{
    Object *o = obj(t, r);
    if (!o) return 0;
    const char *n = o->cls->name;
    if (!strcmp(n, "Ljava/lang/Double;")) return u2d(o->u.words);
    if (!strcmp(n, "Ljava/lang/Float;")) return (double)u2f(o->u.words[0]);
    if (!strcmp(n, "Ljava/lang/Integer;") || !strcmp(n, "Ljava/lang/Short;") || !strcmp(n, "Ljava/lang/Byte;")) return (double)(int32_t)o->u.words[0];
    if (!strcmp(n, "Ljava/lang/Long;")) return (double)(int64_t)vm_wide(o->u.words);
    return 0;
}

static int64_t box_long(Thread *t, Ref r)
{
    Object *o = obj(t, r);
    if (!o) return 0;
    const char *n = o->cls->name;
    if (!strcmp(n, "Ljava/lang/Long;")) return (int64_t)vm_wide(o->u.words);
    if (!strcmp(n, "Ljava/lang/Integer;") || !strcmp(n, "Ljava/lang/Short;") || !strcmp(n, "Ljava/lang/Byte;")) return (int32_t)o->u.words[0];
    if (!strcmp(n, "Ljava/lang/Character;")) return (int64_t)o->u.words[0];
    return 0;
}

/* One %-specification: '%' with its flags, width and precision (grouping commas are dropped). */
struct spec {
    char text[32];
    size_t length;
    char conversion; /* 0 if the format ends first */
};

/* p points at the '%'; returns where the conversion character is. */
static const char *parse_spec(const char *p, struct spec *s)
{
    s->length = 0;
    s->text[s->length++] = *p++;
    for (; *p && strchr("-+ #0123456789.,", *p) && s->length < 20; p++)
        if (*p != ',') s->text[s->length++] = *p;
    s->conversion = *p;
    return p;
}

/* Completes the specification as a C one. */
static const char *c_spec(struct spec *s, const char *conversion)
{
    strcpy(s->text + s->length, conversion);
    return s->text;
}

static const char *boolean_text(const Object *o)
{
    if (!o) return "false";
    if (strcmp(o->cls->name, "Ljava/lang/Boolean;") != 0) return "true";
    return o->u.words[0] ? "true" : "false";
}

static void format_argument(Thread *t, struct spec *s, Ref arg, char *out, size_t cap)
{
    switch (s->conversion) {
    case 'd': case 'x': case 'X': case 'o':
        snprintf(out, cap, c_spec(s, (char[]){'l', 'l', s->conversion, 0}), (long long)box_long(t, arg));
        break;
    case 'f': case 'e': case 'g': case 'E':
        snprintf(out, cap, c_spec(s, (char[]){s->conversion, 0}), box_double(t, arg));
        break;
    case 'c':
        snprintf(out, cap, "%c", (int)box_long(t, arg));
        break;
    case 'b':
        snprintf(out, cap, "%s", boolean_text(obj(t, arg)));
        break;
    default: { /* %s and anything else */
        char *text = vm_string_utf8(t->vm, (Ref)string_value_of(t, arg));
        snprintf(out, cap, c_spec(s, "s"), text);
        free(text);
    }
    }
}

NATIVE(string_format)
{
    if (!a[0]) return npe(t);
    char *format = vm_string_utf8(t->vm, a[0]);
    Object *args = a[1] ? obj(t, a[1]) : NULL;
    uint32_t nargs = args ? args->length : 0, next = 0;
    char out[4096];
    size_t n = 0;
    for (const char *p = format; *p && n < sizeof out - 64; p++) {
        if (*p != '%') { out[n++] = *p; continue; }
        struct spec spec;
        p = parse_spec(p, &spec);
        if (!spec.conversion) break;
        if (spec.conversion == '%') { out[n++] = '%'; continue; }
        if (spec.conversion == 'n') { out[n++] = '\n'; continue; }
        char piece[512];
        format_argument(t, &spec, next < nargs ? args->u.words[next] : 0, piece, sizeof piece);
        next++;
        size_t length = strlen(piece);
        if (length > sizeof out - 1 - n) length = sizeof out - 1 - n; /* truncate rather than overflow */
        memcpy(out + n, piece, length);
        n += length;
    }
    out[n] = 0;
    free(format);
    return vm_new_string_utf8(t, out);
}

void vm_register_format_natives(VM *vm)
{
    R("Ljava/lang/String;", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", string_format);
}
