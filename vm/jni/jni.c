/* JNI 1.6 over VM handles: the functions behind JNIEnv. No executable memory is allocated:
 * jni_entry.S is the only variable-signature call boundary. All VM data is protected by
 * vm_enter/vm_leave (ENTER). */
#include "jni_internal.h"
#include "../threads.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void jni_fatal(const char *message) { fprintf(stderr, "henge JNI: %s\n", message); abort(); }

static Thread *enter(JNIEnv *env)
{
    struct local_env *e = (void *)env;
    if (!e || e->thread->jni_detached || !pthread_equal(e->thread->pthread, pthread_self())) jni_fatal("JNIEnv used on the wrong thread");
    vm_enter(e->thread);
    return e->thread;
}

struct guard { Thread *t; };
static void leave(struct guard *g) { vm_leave(g->t); }
#define ENTER Thread *t = enter(env); struct guard guard __attribute__((cleanup(leave))) = {t}

/* ---- arguments: these throw or abort when native code passed something else ---- */

static Class *mirror(Thread *t, jclass clazz)
{
    Object *o = vm_obj(t->vm, jni_ref(t, clazz));
    if (!o || o->cls != t->vm->cls_class) {
        vm_throw(t, "Ljava/lang/IllegalArgumentException;", "not a Class");
        return NULL;
    }
    return (Class *)(uintptr_t)vm_wide(o->u.words);
}

static Object *object(Thread *t, jobject value)
{
    Object *o = vm_obj(t->vm, jni_ref(t, value));
    if (!o) vm_throw(t, "Ljava/lang/NullPointerException;", NULL);
    return o;
}

static int range(Thread *t, Object *o, jsize start, jsize count)
{
    if (!o) return 0;
    if (start < 0 || count < 0 || (uint32_t)start > o->length || (uint32_t)count > o->length - (uint32_t)start) {
        vm_throw(t, "Ljava/lang/ArrayIndexOutOfBoundsException;", "JNI region");
        return 0;
    }
    return 1;
}

/* ---- classes and exceptions ---- */

static jint j_GetVersion(JNIEnv *env) { (void)env; return JNI_VERSION_1_6; }

static jclass j_FindClass(JNIEnv *env, const char *name)
{
    ENTER;
    if (!name) {
        vm_throw(t, "Ljava/lang/NullPointerException;", "class name");
        return NULL;
    }
    size_t n = strlen(name);
    char *desc = malloc(n + 3);
    if (!desc) {
        vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL);
        return NULL;
    }
    if (name[0] == '[') strcpy(desc, name);
    else sprintf(desc, "L%s;", name);
    Class *c = vm_find_class(t->vm, desc);
    if (!c) vm_throw(t, "Ljava/lang/NoClassDefFoundError;", desc);
    free(desc);
    return c && vm_init_class(t, c) == 0 ? (jclass)jni_local(t, vm_class_object(t, c)) : NULL;
}

static jclass j_GetSuperclass(JNIEnv *env, jclass clazz)
{
    ENTER;
    Class *c = mirror(t, clazz);
    return c && c->super && !(c->access & ACC_INTERFACE) ? (jclass)jni_local(t, vm_class_object(t, c->super)) : NULL;
}

static jboolean j_IsAssignableFrom(JNIEnv *env, jclass from, jclass to)
{
    ENTER;
    Class *a = mirror(t, from), *b = mirror(t, to);
    return a && b && vm_instance_of(a, b);
}

static jclass j_GetObjectClass(JNIEnv *env, jobject value)
{
    ENTER;
    Object *o = object(t, value);
    return o ? (jclass)jni_local(t, vm_class_object(t, o->cls)) : NULL;
}

static jboolean j_IsInstanceOf(JNIEnv *env, jobject value, jclass clazz)
{
    ENTER;
    Class *c = mirror(t, clazz);
    Ref r = jni_ref(t, value);
    return c && (!r || vm_instance_of(vm_obj(t->vm, r)->cls, c));
}

static jobject j_AllocObject(JNIEnv *env, jclass clazz)
{
    ENTER;
    Class *c = mirror(t, clazz);
    if (!c || vm_init_class(t, c)) return NULL;
    if (c->access & (ACC_ABSTRACT | ACC_INTERFACE)) {
        vm_throw(t, "Ljava/lang/InstantiationError;", c->name);
        return NULL;
    }
    return jni_local(t, vm_new_object(t, c));
}

static jint j_Throw(JNIEnv *env, jthrowable exception)
{
    ENTER;
    Ref r = jni_ref(t, exception);
    if (!r) return JNI_ERR;
    t->exception = r;
    return JNI_OK;
}

static jint j_ThrowNew(JNIEnv *env, jclass clazz, const char *message)
{
    ENTER;
    Class *c = mirror(t, clazz);
    if (!c) return JNI_ERR;
    vm_throw(t, c->name, message);
    return t->exception ? JNI_OK : JNI_ERR;
}

static jthrowable j_ExceptionOccurred(JNIEnv *env) { ENTER; return (jthrowable)jni_local(t, t->exception); }
static void j_ExceptionClear(JNIEnv *env) { ENTER; t->exception = 0; }
static jboolean j_ExceptionCheck(JNIEnv *env) { ENTER; return t->exception != 0; }

static void j_ExceptionDescribe(JNIEnv *env)
{
    ENTER;
    Object *o = vm_obj(t->vm, t->exception);
    if (o) fprintf(stderr, "henge JNI exception: %s\n", o->cls->name);
    t->exception = 0;
}

static void j_FatalError(JNIEnv *env, const char *message) { (void)env; jni_fatal(message); }

/* ---- references ---- */

static jint j_PushLocalFrame(JNIEnv *env, jint capacity) { ENTER; return jni_push_frame(t, capacity); }

static jobject j_PopLocalFrame(JNIEnv *env, jobject result)
{
    ENTER;
    Ref r = jni_ref(t, result);
    return jni_local(t, jni_pop_frame(t, r));
}

static jobject j_NewLocalRef(JNIEnv *env, jobject value) { ENTER; return jni_local(t, jni_ref(t, value)); }
static jobject j_NewGlobalRef(JNIEnv *env, jobject value) { ENTER; return jni_new_ref(t, jni_ref(t, value), JNIGlobalRefType); }
static jweak j_NewWeakGlobalRef(JNIEnv *env, jobject value) { ENTER; return jni_new_ref(t, jni_ref(t, value), JNIWeakGlobalRefType); }
static void j_DeleteLocalRef(JNIEnv *env, jobject value) { ENTER; jni_delete_ref(t, value, JNILocalRefType); }
static void j_DeleteGlobalRef(JNIEnv *env, jobject value) { ENTER; jni_delete_ref(t, value, JNIGlobalRefType); }
static void j_DeleteWeakGlobalRef(JNIEnv *env, jweak value) { ENTER; jni_delete_ref(t, value, JNIWeakGlobalRefType); }
static jboolean j_IsSameObject(JNIEnv *env, jobject a, jobject b) { ENTER; return jni_ref(t, a) == jni_ref(t, b); }

static jobjectRefType j_GetObjectRefType(JNIEnv *env, jobject value)
{
    ENTER;
    struct reference *r = jni_ref_cell(t, value);
    return r ? r->kind : JNIInvalidRefType;
}

static jint j_EnsureLocalCapacity(JNIEnv *env, jint capacity)
{
    ENTER;
    if (capacity < 0 || capacity > (1 << 20)) {
        vm_throw(t, "Ljava/lang/OutOfMemoryError;", "JNI local capacity");
        return JNI_ERR;
    }
    return JNI_OK;
}

/* ---- members and calls ---- */

static jmethodID method_id(Thread *t, jclass clazz, const char *name, const char *sig, int is_static)
{
    Class *c = mirror(t, clazz);
    if (!c || vm_init_class(t, c)) return NULL;
    Method *m = name && sig ? vm_find_method(c, name, sig) : NULL;
    if (!m || !!(m->access & ACC_STATIC) != is_static) {
        vm_throw(t, "Ljava/lang/NoSuchMethodError;", name);
        return NULL;
    }
    return (jmethodID)m;
}

static jmethodID j_GetMethodID(JNIEnv *env, jclass c, const char *name, const char *sig) { ENTER; return method_id(t, c, name, sig, 0); }
static jmethodID j_GetStaticMethodID(JNIEnv *env, jclass c, const char *name, const char *sig) { ENTER; return method_id(t, c, name, sig, 1); }

static jfieldID field_id(Thread *t, jclass clazz, const char *name, const char *sig, int is_static)
{
    Class *c = mirror(t, clazz);
    if (!c || vm_init_class(t, c)) return NULL;
    for (; c && name && sig; c = c->super) {
        for (unsigned i = 0; i < c->nfields; i++) {
            Field *f = &c->fields[i];
            if (!!(f->access & ACC_STATIC) == is_static && !strcmp(f->name, name) && !strcmp(f->type_desc, sig))
                return (jfieldID)f;
        }
    }
    vm_throw(t, "Ljava/lang/NoSuchFieldError;", name);
    return NULL;
}

static jfieldID j_GetFieldID(JNIEnv *env, jclass c, const char *name, const char *sig) { ENTER; return field_id(t, c, name, sig, 0); }
static jfieldID j_GetStaticFieldID(JNIEnv *env, jclass c, const char *name, const char *sig) { ENTER; return field_id(t, c, name, sig, 1); }

static uint32_t *field_address(Thread *t, jobject value, jfieldID id, int is_static)
{
    Field *f = (Field *)id;
    if (!f || !!(f->access & ACC_STATIC) != is_static) jni_fatal("invalid field ID");
    if (is_static) return f->cls->statics + f->offset;
    Object *o = object(t, value);
    if (o && !vm_instance_of(o->cls, f->cls)) jni_fatal("field ID does not belong to object");
    return o ? o->u.words + f->offset : NULL;
}

/* AAPCS64 va_list; a V entry receives a pointer to this >16-byte aggregate. */
struct android_va { uint8_t *stack, *gr_top, *vr_top; int32_t gr_offs, vr_offs; };

static uint64_t va_next(struct android_va *v, int fp)
{
    uint8_t *p;
    int32_t *offset = fp ? &v->vr_offs : &v->gr_offs;
    if (*offset < 0) {
        p = (fp ? v->vr_top : v->gr_top) + *offset;
        *offset += fp ? 16 : 8;
    } else {
        p = v->stack;
        v->stack += 8;
    }
    uint64_t bits;
    memcpy(&bits, p, 8);
    return bits;
}

/* What Call<Type>Method, CallNonvirtual... and CallStatic... do with the method. */
enum call_mode { CALL_VIRTUAL, CALL_NONVIRTUAL, CALL_STATIC };

/* The arguments are in values or va; the generated functions pass one of them. */
static uint64_t call_method(Thread *t, jobject receiver, jmethodID id, const jvalue *values, struct android_va *va,
                            enum call_mode mode)
{
    Method *m = (Method *)id;
    if (!m || t->exception) return 0;
    int is_static = (m->access & ACC_STATIC) != 0;
    if (is_static != (mode == CALL_STATIC)) jni_fatal("static/instance method mismatch");
    if (vm_init_class(t, m->cls)) return 0;
    uint32_t *words = calloc(m->arg_words ? m->arg_words : 1, sizeof *words);
    if (!words) {
        vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL);
        return 0;
    }
    size_t word = 0, n = 0;
    if (!is_static) {
        Ref r = jni_ref(t, receiver);
        if (!r) {
            free(words);
            vm_throw(t, "Ljava/lang/NullPointerException;", NULL);
            return 0;
        }
        words[word++] = r;
        if (mode == CALL_VIRTUAL) {
            Method *v = vm_lookup_virtual(vm_obj(t->vm, r)->cls, m->sig);
            if (v) m = v;
        }
    }
    for (const char *p = strchr(m->sig, '(') + 1; *p != ')'; p = descriptor_next(p), n++) {
        char type = *p;
        uint64_t bits = 0;
        if (va) {
            bits = va_next(va, type == 'F' || type == 'D');
            if (type == 'F') {
                double d;
                memcpy(&d, &bits, 8);
                bits = f2u((float)d);
            }
        } else if (values) {
            if (type == 'L' || type == '[') bits = (uintptr_t)values[n].l;
            else if (type == 'D' || type == 'J') memcpy(&bits, &values[n], 8);
            else memcpy(&bits, &values[n], 4);
        }
        if (type == 'L' || type == '[') bits = jni_ref(t, (jobject)(uintptr_t)bits);
        words[word++] = (uint32_t)bits;
        if (type == 'D' || type == 'J') words[word++] = (uint32_t)(bits >> 32);
    }
    uint64_t result = vm_invoke(t, m, words);
    free(words);
    return result;
}

static jint j_RegisterNatives(JNIEnv *env, jclass clazz, const JNINativeMethod *methods, jint count)
{
    ENTER;
    Class *c = mirror(t, clazz);
    if (!c || count < 0 || (!methods && count)) return JNI_ERR;
    /* Validate the whole batch before mutating any method. */
    for (jint i = 0; i < count; i++) {
        Method *m = methods[i].name && methods[i].signature ? vm_find_method(c, methods[i].name, methods[i].signature) : NULL;
        if (!m || !(m->access & ACC_NATIVE) || !methods[i].fnPtr) {
            vm_throw(t, "Ljava/lang/NoSuchMethodError;", methods[i].name);
            return JNI_ERR;
        }
    }
    struct loaded_library *loading = ((struct local_env *)t->jni_env)->loading;
    struct registration *changes = NULL;
    for (jint i = 0; i < count; i++) {
        Method *m = vm_find_method(c, methods[i].name, methods[i].signature);
        struct registration *r = malloc(sizeof *r);
        if (!r) {
            while (changes) {
                r = changes;
                changes = r->next;
                free(r);
            }
            vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL);
            return JNI_ERR;
        }
        *r = (struct registration){m, m->jni_native, changes};
        changes = r;
    }
    for (jint i = 0; i < count; i++) vm_find_method(c, methods[i].name, methods[i].signature)->jni_native = methods[i].fnPtr;
    while (changes) {
        struct registration *r = changes;
        changes = r->next;
        if (loading) {
            r->next = loading->registrations;
            loading->registrations = r;
        } else {
            free(r);
        }
    }
    return JNI_OK;
}

static jint j_UnregisterNatives(JNIEnv *env, jclass clazz)
{
    ENTER;
    Class *c = mirror(t, clazz);
    if (!c) return JNI_ERR;
    for (unsigned i = 0; i < c->nmethods; i++) c->methods[i].jni_native = NULL;
    return JNI_OK;
}

static jint j_GetJavaVM(JNIEnv *env, JavaVM **out)
{
    ENTER;
    if (!out) return JNI_ERR;
    *out = (JavaVM *)jni_state(t->vm);
    return JNI_OK;
}

/* ---- strings ---- */

static Object *string(Thread *t, jstring value)
{
    Object *o = object(t, value);
    if (o && o->kind != OBJ_STRING) jni_fatal("expected a string");
    return o;
}

/* Encodes UTF-16 as modified UTF-8 (NUL takes two bytes, surrogates stay separate) and returns the
 * size; out may be NULL. */
static size_t mutf8(char *out, const uint16_t *chars, size_t n)
{
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned c = chars[i];
        size_t bytes = c && c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
        if (out && bytes == 1) {
            out[k] = (char)c;
        } else if (out && bytes == 2) {
            out[k] = (char)(0xc0 | c >> 6);
            out[k + 1] = (char)(0x80 | (c & 63));
        } else if (out) {
            out[k] = (char)(0xe0 | c >> 12);
            out[k + 1] = (char)(0x80 | ((c >> 6) & 63));
            out[k + 2] = (char)(0x80 | (c & 63));
        }
        k += bytes;
    }
    return k;
}

static jstring j_NewString(JNIEnv *env, const jchar *chars, jsize n)
{
    ENTER;
    if (n < 0 || (!chars && n)) {
        vm_throw(t, "Ljava/lang/IllegalArgumentException;", "string length");
        return NULL;
    }
    return (jstring)jni_local(t, vm_new_string_utf16(t, chars, (uint32_t)n));
}

static jstring j_NewStringUTF(JNIEnv *env, const char *chars)
{ ENTER; return chars ? (jstring)jni_local(t, vm_new_string_utf8(t, chars)) : NULL; }

static jsize j_GetStringLength(JNIEnv *env, jstring value)
{
    ENTER;
    Object *o = string(t, value);
    return o ? (jsize)o->length : 0;
}

static jsize j_GetStringUTFLength(JNIEnv *env, jstring value)
{
    ENTER;
    Object *o = string(t, value);
    return o ? (jsize)mutf8(NULL, o->u.chars, o->length) : 0;
}

static const jchar *j_GetStringChars(JNIEnv *env, jstring value, jboolean *copy)
{
    ENTER;
    Object *o = string(t, value);
    if (!o || !jni_lease(t, jni_ref(t, value), o->u.chars, NULL)) return NULL;
    if (copy) *copy = JNI_FALSE;
    return o->u.chars;
}

static void j_ReleaseStringChars(JNIEnv *env, jstring value, const jchar *chars) { ENTER; jni_release(t, jni_ref(t, value), chars, 0); }

static const char *j_GetStringUTFChars(JNIEnv *env, jstring value, jboolean *copy)
{
    ENTER;
    Object *o = string(t, value);
    if (!o) return NULL;
    char *buf = malloc(mutf8(NULL, o->u.chars, o->length) + 1);
    if (!buf) {
        vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL);
        return NULL;
    }
    buf[mutf8(buf, o->u.chars, o->length)] = 0;
    if (!jni_lease(t, jni_ref(t, value), buf, buf)) return NULL;
    if (copy) *copy = JNI_TRUE;
    return buf;
}

static void j_ReleaseStringUTFChars(JNIEnv *env, jstring value, const char *chars) { ENTER; jni_release(t, jni_ref(t, value), chars, 0); }

static void j_GetStringRegion(JNIEnv *env, jstring value, jsize start, jsize n, jchar *out)
{
    ENTER;
    Object *o = string(t, value);
    if (range(t, o, start, n) && n) memcpy(out, o->u.chars + start, (size_t)n * 2);
}

static void j_GetStringUTFRegion(JNIEnv *env, jstring value, jsize start, jsize n, char *out)
{
    ENTER;
    Object *o = string(t, value);
    if (range(t, o, start, n)) mutf8(out, o->u.chars + start, (size_t)n);
}

/* ---- arrays ---- */

static Object *array(Thread *t, jarray value, char kind)
{
    Object *o = object(t, value);
    if (o && (o->kind != OBJ_ARRAY || (kind && o->cls->array_kind != kind))) jni_fatal("array element type mismatch");
    return o;
}

static jsize j_GetArrayLength(JNIEnv *env, jarray value)
{
    ENTER;
    Object *o = array(t, value, 0);
    return o ? (jsize)o->length : 0;
}

static jobjectArray j_NewObjectArray(JNIEnv *env, jsize n, jclass clazz, jobject initial)
{
    ENTER;
    Class *c = mirror(t, clazz);
    if (!c) return NULL;
    if (n < 0) {
        vm_throw(t, "Ljava/lang/NegativeArraySizeException;", NULL);
        return NULL;
    }
    char *desc = malloc(strlen(c->name) + 2);
    if (!desc) {
        vm_throw(t, "Ljava/lang/OutOfMemoryError;", NULL);
        return NULL;
    }
    sprintf(desc, "[%s", c->name);
    Class *ac = vm_array_class(t->vm, desc);
    free(desc);
    Ref r = vm_new_array(t, ac, (uint32_t)n), value = jni_ref(t, initial);
    Object *o = vm_obj(t->vm, r);
    if (!o) return NULL;
    if (value && !vm_instance_of(vm_obj(t->vm, value)->cls, c)) {
        vm_throw(t, "Ljava/lang/ArrayStoreException;", NULL);
        return NULL;
    }
    for (jsize i = 0; i < n; i++) o->u.words[i] = value;
    return (jobjectArray)jni_local(t, r);
}

static jobject j_GetObjectArrayElement(JNIEnv *env, jobjectArray value, jsize index)
{
    ENTER;
    Object *o = array(t, value, 0);
    if (o && o->cls->array_kind != 'L' && o->cls->array_kind != '[') jni_fatal("expected object array");
    return range(t, o, index, 1) ? jni_local(t, o->u.words[index]) : NULL;
}

static void j_SetObjectArrayElement(JNIEnv *env, jobjectArray value, jsize index, jobject item)
{
    ENTER;
    Object *o = array(t, value, 0);
    if (!range(t, o, index, 1)) return;
    if (o->cls->array_kind != 'L' && o->cls->array_kind != '[') jni_fatal("expected object array");
    Ref r = jni_ref(t, item);
    if (r && !vm_instance_of(vm_obj(t->vm, r)->cls, o->cls->component)) {
        vm_throw(t, "Ljava/lang/ArrayStoreException;", NULL);
        return;
    }
    o->u.words[index] = r;
}

static void *j_GetPrimitiveArrayCritical(JNIEnv *env, jarray value, jboolean *copy)
{
    ENTER;
    Object *o = array(t, value, 0);
    if (!o) return NULL;
    if (o->cls->array_kind == 'L' || o->cls->array_kind == '[') jni_fatal("expected primitive array");
    if (!jni_lease(t, jni_ref(t, value), o->u.bytes, NULL)) return NULL;
    if (copy) *copy = JNI_FALSE;
    return o->u.bytes;
}

static void j_ReleasePrimitiveArrayCritical(JNIEnv *env, jarray value, void *ptr, jint mode)
{ ENTER; jni_release(t, jni_ref(t, value), ptr, mode == JNI_COMMIT); }

/* ---- monitors, direct buffers and reflection ---- */

static jint j_MonitorEnter(JNIEnv *env, jobject value)
{ ENTER; return object(t, value) && !vm_monitor_enter(t, jni_ref(t, value)) ? JNI_OK : JNI_ERR; }

static jint j_MonitorExit(JNIEnv *env, jobject value)
{
    ENTER;
    Ref pending = t->exception; /* native code unlocks with an exception pending */
    t->exception = 0;
    int ok = object(t, value) && !vm_monitor_exit(t, jni_ref(t, value));
    if (pending) t->exception = pending;
    return ok ? JNI_OK : JNI_ERR;
}

static jobject j_NewDirectByteBuffer(JNIEnv *env, void *address, jlong capacity)
{
    ENTER;
    if (!address || capacity < 0 || capacity > INT32_MAX) {
        vm_throw(t, "Ljava/lang/IllegalArgumentException;", "direct buffer");
        return NULL;
    }
    uint64_t p = (uintptr_t)address;
    uint32_t args[3] = {(uint32_t)p, (uint32_t)(p >> 32), (uint32_t)capacity};
    Ref r = (Ref)vm_call_static(t, "Ljava/nio/ByteBuffer;", "henge_wrap", "(JI)Ljava/nio/ByteBuffer;", args);
    return t->exception ? NULL : jni_local(t, r);
}

static void *j_GetDirectBufferAddress(JNIEnv *env, jobject value)
{
    ENTER;
    int64_t capacity;
    return vm_direct_buffer(t, jni_ref(t, value), &capacity);
}

static jlong j_GetDirectBufferCapacity(JNIEnv *env, jobject value)
{
    ENTER;
    int64_t capacity;
    vm_direct_buffer(t, jni_ref(t, value), &capacity);
    return capacity;
}

/* java.lang.reflect objects hold the VM's Method or Field, which is also what JNI's ids are. */
static jobject to_reflected(Thread *t, const char *class_name, const void *id)
{
    Class *c = vm_find_class(t->vm, class_name);
    if (!id || !c || vm_init_class(t, c)) return NULL;
    Ref r = vm_new_object(t, c);
    if (!r) return NULL;
    uint64_t bits = (uintptr_t)id;
    memcpy(&vm_obj(t->vm, r)->u.words[vm_field_offset(c, "handle")], &bits, 8);
    return jni_local(t, r);
}

static void *from_reflected(Thread *t, jobject value, const char *class_name)
{
    Object *o = object(t, value);
    if (!o) return NULL;
    if (!vm_instance_of(o->cls, vm_find_class(t->vm, class_name))) {
        vm_throw(t, "Ljava/lang/IllegalArgumentException;", o->cls->name);
        return NULL;
    }
    return (void *)(uintptr_t)vm_wide(&o->u.words[vm_field_offset(o->cls, "handle")]);
}

static jobject j_ToReflectedMethod(JNIEnv *env, jclass clazz, jmethodID id, jboolean is_static)
{
    ENTER;
    (void)clazz;
    (void)is_static;
    Method *m = (Method *)id;
    return to_reflected(t, m && !strcmp(m->name, "<init>") ? "Ljava/lang/reflect/Constructor;" : "Ljava/lang/reflect/Method;", m);
}

static jobject j_ToReflectedField(JNIEnv *env, jclass clazz, jfieldID id, jboolean is_static)
{
    ENTER;
    (void)clazz;
    (void)is_static;
    return to_reflected(t, "Ljava/lang/reflect/Field;", id);
}

static jmethodID j_FromReflectedMethod(JNIEnv *env, jobject method)
{ ENTER; return (jmethodID)from_reflected(t, method, "Ljava/lang/reflect/Executable;"); }
static jfieldID j_FromReflectedField(JNIEnv *env, jobject field)
{ ENTER; return (jfieldID)from_reflected(t, field, "Ljava/lang/reflect/Field;"); }

/* Generated typed entry points, array/field access, and AAPCS64 variadic declarations. */
#include "jni_generated.inc"
