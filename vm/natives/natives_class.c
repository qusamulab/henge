/* java.lang.Class and java.lang.reflect.Array. */
#include "natives.h"

#include <stdio.h>
#include <stdlib.h>

/* ---- java.lang.Class ---- */

static const struct { char descriptor; const char *name; } k_primitives[] = {
    {'V', "void"}, {'Z', "boolean"}, {'B', "byte"}, {'C', "char"}, {'S', "short"},
    {'I', "int"}, {'J', "long"}, {'F', "float"}, {'D', "double"},
};
#define PRIMITIVE_COUNT (sizeof k_primitives / sizeof k_primitives[0])

static const char *primitive_name(char descriptor)
{
    for (size_t i = 0; i < PRIMITIVE_COUNT; i++)
        if (k_primitives[i].descriptor == descriptor) return k_primitives[i].name;
    return "void";
}

static char primitive_descriptor(const char *name)
{
    for (size_t i = 0; i < PRIMITIVE_COUNT; i++)
        if (!strcmp(k_primitives[i].name, name)) return k_primitives[i].descriptor;
    return 'V';
}

NATIVE(class_get_name)
{
    Class *c = mirror_class(t, a[0]);
    char buf[512];
    const char *n = c->name;
    if (n[1] == 0) {
        snprintf(buf, sizeof buf, "%s", primitive_name(n[0]));
    } else if (n[0] == 'L') {
        snprintf(buf, sizeof buf, "%s", n + 1);
        buf[strlen(buf) - 1] = 0;
    } else {
        snprintf(buf, sizeof buf, "%s", n);
    }
    for (char *p = buf; *p; p++) if (*p == '/') *p = '.';
    return vm_new_string_utf8(t, buf);
}

NATIVE(class_is_instance)
{
    if (!a[1]) return 0;
    return vm_instance_of(obj(t, a[1])->cls, mirror_class(t, a[0]));
}

NATIVE(class_is_array) { return mirror_class(t, a[0])->array_kind != 0; }
NATIVE(class_is_interface) { return (mirror_class(t, a[0])->access & ACC_INTERFACE) != 0; }

NATIVE(class_get_superclass)
{
    Class *s = mirror_class(t, a[0])->super;
    return s ? vm_class_object(t, s) : 0;
}

NATIVE(class_get_component_type)
{
    Class *c = mirror_class(t, a[0]);
    return c->component ? vm_class_object(t, c->component) : 0;
}

NATIVE(class_enum_constants)
{
    Class *c = mirror_class(t, a[0]);
    char proto[600];
    snprintf(proto, sizeof proto, "()[%s", c->name);
    Method *m = vm_find_method(c, "values", proto);
    if (!m || !(m->access & ACC_STATIC)) return 0;
    if (vm_init_class(t, c) != 0) return 0;
    return vm_invoke(t, m, NULL);
}

NATIVE(class_hash_code) { (void)t; return a[0] * 0x9E3779B1u >> 1; }

NATIVE(class_for_name)
{
    if (!a[0]) { npe(t); return 0; }
    char *n = vm_string_utf8(t->vm, a[0]);
    char desc[512];
    for (char *p = n; *p; p++) if (*p == '.') *p = '/';
    if (n[0] == '[') snprintf(desc, sizeof desc, "%s", n);
    else snprintf(desc, sizeof desc, "L%s;", n);
    Class *c = vm_find_class(t->vm, desc);
    if (!c) {
        vm_throw(t, "Ljava/lang/ClassNotFoundException;", n);
        free(n);
        return 0;
    }
    free(n);
    return vm_class_object(t, c);
}

NATIVE(class_get_primitive)
{
    char *n = vm_string_utf8(t->vm, a[0]);
    char d = primitive_descriptor(n);
    free(n);
    return vm_class_object(t, vm_primitive_class(t->vm, d));
}

NATIVE(class_get_modifiers) { return mirror_class(t, a[0])->access & 0xffff; }
NATIVE(class_is_assignable) { if (!a[1]) return (uint64_t)npe(t); return (uint64_t)vm_instance_of(mirror_class(t, a[1]), mirror_class(t, a[0])); }
NATIVE(class_get_interfaces)
{
    Class *c = mirror_class(t, a[0]);
    Ref r = vm_new_array(t, vm_array_class(t->vm, "[Ljava/lang/Class;"), c->ninterfaces);
    for (unsigned i = 0; r && i < c->ninterfaces; i++) {
        Ref item = vm_class_object(t, c->interfaces[i]);
        obj(t, r)->u.words[i] = item;
    }
    return r;
}
enum { MEMBER_METHODS, MEMBER_CONSTRUCTORS, MEMBER_FIELDS }; /* the argument of Class.members */

NATIVE(class_members)
{
    Class *c = mirror_class(t, a[0]);
    int kind = (int)a[1];
    unsigned n = kind == MEMBER_FIELDS ? c->nfields : c->nmethods, used = 0;
    uint64_t *found = malloc((n ? n : 1) * sizeof *found);
    if (!found) { vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL); return 0; }
    for (unsigned i = 0; i < n; i++) {
        if (kind == MEMBER_FIELDS) { found[used++] = (uintptr_t)&c->fields[i]; continue; }
        const char *name = c->methods[i].name;
        if (*name == '<' ? kind == MEMBER_CONSTRUCTORS && !strcmp(name, "<init>") : kind == MEMBER_METHODS) found[used++] = (uintptr_t)&c->methods[i];
    }
    Ref r = vm_new_array(t, vm_array_class(t->vm, "[J"), used);
    if (r) memcpy(obj(t, r)->u.bytes, found, used * sizeof *found);
    free(found);
    return r;
}

/* ---- java.lang.reflect.Array ---- */

static Ref make_multi(Thread *t, Class *array_cls, const uint32_t *dims, uint32_t ndims)
{
    if ((int32_t)dims[0] < 0) {
        vm_throw(t, "Ljava/lang/NegativeArraySizeException;", NULL);
        return 0;
    }
    Ref r = vm_new_array(t, array_cls, dims[0]);
    if (t->exception || ndims == 1)
        return r;
    for (uint32_t i = 0; i < dims[0]; i++) {
        Ref sub = make_multi(t, array_cls->component, dims + 1, ndims - 1);
        if (t->exception) return 0;
        ((uint32_t *)vm_obj(t->vm, r)->u.bytes)[i] = sub;
    }
    return r;
}

static uint64_t new_array_dims(Thread *t, Ref component, const uint32_t *dims, uint32_t ndims)
{
    Class *c = mirror_class(t, component);
    char desc[512];
    uint32_t k = 0;
    for (uint32_t i = 0; i < ndims; i++) desc[k++] = '[';
    snprintf(desc + k, sizeof desc - k, "%s", c->name);
    Class *ac = vm_find_class(t->vm, desc);
    if (!ac) { vm_throw(t, "Ljava/lang/NoClassDefFoundError;", desc); return 0; }
    return make_multi(t, ac, dims, ndims);
}

NATIVE(array_new_instance1) { uint32_t d[1] = {a[1]}; return new_array_dims(t, a[0], d, 1); }

NATIVE(array_new_instance_n)
{
    if (!a[1]) return npe(t);
    Object *dims = obj(t, a[1]);
    if (dims->length == 0) { vm_throw(t, "Ljava/lang/IllegalArgumentException;", "no dimensions"); return 0; }
    uint32_t copy[16];
    uint32_t n = dims->length > 16 ? 16 : dims->length;
    memcpy(copy, dims->u.bytes, (size_t)n * 4);
    return new_array_dims(t, a[0], copy, n);
}

NATIVE(array_get_length)
{
    if (!a[0]) return npe(t);
    return obj(t, a[0])->length;
}

void vm_register_class_natives(VM *vm)
{
    R("Ljava/lang/Class;", "getName", "()Ljava/lang/String;", class_get_name);
    R("Ljava/lang/Class;", "isInstance", "(Ljava/lang/Object;)Z", class_is_instance);
    R("Ljava/lang/Class;", "isArray", "()Z", class_is_array);
    R("Ljava/lang/Class;", "isInterface", "()Z", class_is_interface);
    R("Ljava/lang/Class;", "getSuperclass", "()Ljava/lang/Class;", class_get_superclass);
    R("Ljava/lang/Class;", "getComponentType", "()Ljava/lang/Class;", class_get_component_type);
    R("Ljava/lang/Class;", "hashCode", "()I", class_hash_code);
    R("Ljava/lang/Class;", "getEnumConstants", "()[Ljava/lang/Object;", class_enum_constants);
    R("Ljava/lang/Class;", "getPrimitiveClass", "(Ljava/lang/String;)Ljava/lang/Class;", class_get_primitive);
    R("Ljava/lang/Class;", "forName", "(Ljava/lang/String;)Ljava/lang/Class;", class_for_name);
    R("Ljava/lang/Class;", "getModifiers", "()I", class_get_modifiers);
    R("Ljava/lang/Class;", "getInterfaces", "()[Ljava/lang/Class;", class_get_interfaces);
    R("Ljava/lang/Class;", "isAssignableFrom", "(Ljava/lang/Class;)Z", class_is_assignable);
    R("Ljava/lang/Class;", "members", "(I)[J", class_members);
    R("Ljava/lang/reflect/Array;", "newInstance", "(Ljava/lang/Class;I)Ljava/lang/Object;", array_new_instance1);
    R("Ljava/lang/reflect/Array;", "newInstance", "(Ljava/lang/Class;[I)Ljava/lang/Object;", array_new_instance_n);
    R("Ljava/lang/reflect/Array;", "getLength", "(Ljava/lang/Object;)I", array_get_length);
}
