/* java.lang.reflect: members are handles to the VM's Method and Field; Java code does the checking. */
#include "natives.h"

#include <stdio.h>
#include <stdlib.h>

static Class *class_of(Thread *t, Ref mirror) { return (Class *)(uintptr_t)vm_wide(obj(t, mirror)->u.words); }
static Method *method_of(const uint32_t *a) { return (Method *)(uintptr_t)vm_wide(a); }
static Field *field_of(const uint32_t *a) { return (Field *)(uintptr_t)vm_wide(a); }

/* The class named by the first descriptor in p; throws if there is none. */
static Ref type_object(Thread *t, const char *p)
{
    const char *end = p;
    while (*end == '[') end++;
    end = *end == 'L' ? strchr(end, ';') : end;
    char *desc = strndup(p, (size_t)(end + 1 - p));
    if (!desc) { vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL); return 0; }
    Class *c = desc[1] ? vm_find_class(t->vm, desc) : vm_primitive_class(t->vm, desc[0]);
    if (!c) vm_throw(t, "Ljava/lang/NoClassDefFoundError;", desc);
    free(desc);
    return c ? vm_class_object(t, c) : 0;
}
static const char *next_type(const char *p)
{
    while (*p == '[') p++;
    return (*p == 'L' ? strchr(p, ';') : p) + 1;
}

/* ---- boxes ---- */

static const char *box_class(char type)
{
    switch (type) {
    case 'Z': return "Ljava/lang/Boolean;"; case 'B': return "Ljava/lang/Byte;"; case 'C': return "Ljava/lang/Character;";
    case 'S': return "Ljava/lang/Short;"; case 'I': return "Ljava/lang/Integer;"; case 'J': return "Ljava/lang/Long;";
    case 'F': return "Ljava/lang/Float;"; default: return "Ljava/lang/Double;";
    }
}
static Ref box(Thread *t, char type, uint64_t bits)
{
    if (type == 'V') return 0;
    if (type == 'L' || type == '[') return (Ref)bits;
    char proto[40];
    snprintf(proto, sizeof proto, "(%c)%s", type, box_class(type));
    uint32_t words[2] = {(uint32_t)bits, (uint32_t)(bits >> 32)};
    return (Ref)vm_call_static(t, box_class(type), "valueOf", proto, words);
}
/* Stores value as `type` at out; returns the words used. */
static uint32_t unbox(Thread *t, char type, Ref value, uint32_t *out)
{
    if (type == 'L' || type == '[') { *out = value; return 1; }
    Object *o = obj(t, value);
    uint32_t n = vm_type_words(type);
    memcpy(out, &o->u.words[vm_field_offset(o->cls, "value")], n * 4);
    return n;
}

/* ---- Class ---- */

NATIVE(class_get_modifiers) { return class_of(t, a[0])->access & 0xffff; }
NATIVE(class_is_assignable) { if (!a[1]) return (uint64_t)npe(t); return (uint64_t)vm_instance_of(class_of(t, a[1]), class_of(t, a[0])); }
NATIVE(class_get_interfaces)
{
    Class *c = class_of(t, a[0]);
    Ref r = vm_new_array(t, vm_array_class(t->vm, "[Ljava/lang/Class;"), c->ninterfaces);
    for (unsigned i = 0; r && i < c->ninterfaces; i++) {
        Ref item = vm_class_object(t, c->interfaces[i]);
        obj(t, r)->u.words[i] = item;
    }
    return r;
}
NATIVE(class_members)
{
    Class *c = class_of(t, a[0]);
    int kind = (int)a[1];
    unsigned n = kind == 2 ? c->nfields : c->nmethods, used = 0;
    uint64_t *found = malloc((n ? n : 1) * sizeof *found);
    if (!found) { vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL); return 0; }
    for (unsigned i = 0; i < n; i++) {
        if (kind == 2) { found[used++] = (uintptr_t)&c->fields[i]; continue; }
        const char *name = c->methods[i].name;
        if (*name == '<' ? kind == 1 && !strcmp(name, "<init>") : kind == 0) found[used++] = (uintptr_t)&c->methods[i];
    }
    Ref r = vm_new_array(t, vm_array_class(t->vm, "[J"), used);
    if (r) memcpy(obj(t, r)->u.bytes, found, used * sizeof *found);
    free(found);
    return r;
}

/* ---- Executable ---- */

NATIVE(method_name) { return vm_new_string_utf8(t, method_of(a)->name); }
NATIVE(method_declaring) { return vm_class_object(t, method_of(a)->cls); }
NATIVE(method_modifiers) { (void)t; return method_of(a)->access; }
NATIVE(method_types)
{
    const char *params = strchr(method_of(a)->sig, '(') + 1;
    uint32_t n = 1;
    for (const char *p = params; *p != ')'; p = next_type(p)) n++;
    Ref r = vm_new_array(t, vm_array_class(t->vm, "[Ljava/lang/Class;"), n);
    const char *p = params;
    for (uint32_t i = 0; r && i < n; i++) {
        if (*p == ')') p++;
        Ref item = type_object(t, p);
        if (!item) return 0;
        obj(t, r)->u.words[i] = item;
        p = next_type(p);
    }
    return r;
}
NATIVE(method_invoke)
{
    Method *m = method_of(a);
    Ref receiver = a[2];
    if (vm_init_class(t, m->cls)) return 0;
    uint32_t words[256], n = 0; /* a method takes at most 255 */
    if (!(m->access & ACC_STATIC)) {
        words[n++] = receiver;
        if (!(m->access & (ACC_PRIVATE | ACC_CONSTRUCTOR))) {
            Method *v = vm_lookup_virtual(obj(t, receiver)->cls, m->sig);
            if (v) m = v;
        }
    }
    Object *args = obj(t, a[3]);
    const char *p = strchr(m->sig, '(') + 1;
    for (uint32_t i = 0; *p != ')'; p = next_type(p), i++) n += unbox(t, *p, args->u.words[i], &words[n]);
    uint64_t result = vm_invoke(t, m, words);
    return t->exception ? 0 : box(t, p[1], result);
}
NATIVE(constructor_allocate)
{
    Class *c = class_of(t, a[0]);
    if (vm_init_class(t, c)) return 0;
    return c == t->vm->cls_string ? vm_new_string_utf16(t, NULL, 0) : vm_new_object(t, c);
}

/* ---- Field ---- */

NATIVE(field_name) { return vm_new_string_utf8(t, field_of(a)->name); }
NATIVE(field_declaring) { return vm_class_object(t, field_of(a)->cls); }
NATIVE(field_type) { return type_object(t, field_of(a)->type_desc); }
NATIVE(field_modifiers) { (void)t; return field_of(a)->access; }
static uint32_t *field_words(Thread *t, Field *field, Ref receiver)
{
    if (!(field->access & ACC_STATIC)) return obj(t, receiver)->u.words + field->offset;
    return vm_init_class(t, field->cls) ? NULL : field->cls->statics + field->offset;
}
NATIVE(field_load)
{
    Field *field = field_of(a);
    uint32_t *p = field_words(t, field, a[2]);
    return p ? box(t, field->type, vm_type_words(field->type) == 2 ? vm_wide(p) : *p) : 0;
}
NATIVE(field_store)
{
    uint32_t *p = field_words(t, field_of(a), a[2]);
    if (p) unbox(t, field_of(a)->type, a[3], p);
    return 0;
}

void vm_register_reflect_natives(VM *vm)
{
    R("Ljava/lang/Class;", "getModifiers", "()I", class_get_modifiers);
    R("Ljava/lang/Class;", "getInterfaces", "()[Ljava/lang/Class;", class_get_interfaces);
    R("Ljava/lang/Class;", "isAssignableFrom", "(Ljava/lang/Class;)Z", class_is_assignable);
    R("Ljava/lang/Class;", "members", "(I)[J", class_members);
#define E(name, proto, fn) R("Ljava/lang/reflect/Executable;", name, proto, fn)
    E("name", "(J)Ljava/lang/String;", method_name);
    E("declaring", "(J)Ljava/lang/Class;", method_declaring);
    E("modifiers", "(J)I", method_modifiers);
    E("types", "(J)[Ljava/lang/Class;", method_types);
    E("invoke", "(JLjava/lang/Object;[Ljava/lang/Object;)Ljava/lang/Object;", method_invoke);
    R("Ljava/lang/reflect/Constructor;", "allocate", "(Ljava/lang/Class;)Ljava/lang/Object;", constructor_allocate);
#define F(name, proto, fn) R("Ljava/lang/reflect/Field;", name, proto, fn)
    F("name", "(J)Ljava/lang/String;", field_name);
    F("declaring", "(J)Ljava/lang/Class;", field_declaring);
    F("type", "(J)Ljava/lang/Class;", field_type);
    F("modifiers", "(J)I", field_modifiers);
    F("load", "(JLjava/lang/Object;)Ljava/lang/Object;", field_load);
    F("store", "(JLjava/lang/Object;Ljava/lang/Object;)V", field_store);
}
