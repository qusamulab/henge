/* Shared by the JNI bridge's files:
 *   jni.c       JNIEnv functions called by native code (plus the generated typed ones)
 *   jni_refs.c  references, local frames, leased string / array contents
 *   jni_call.c  native method calls and library loading
 *   jni_vm.c    JavaVM functions, JNIEnv creation, lifetime */
#ifndef HENGE_JNI_INTERNAL_H
#define HENGE_JNI_INTERNAL_H

#include "../dex/descriptors.h"
#include "../vm.h"
#include "henge/jni.h"

#include <string.h>

struct henge_image;

struct registration { Method *method; void *previous; struct registration *next; };
struct local_env {
    const struct JNINativeInterface *functions; /* JNIEnv* is a pointer to this first field */
    Thread *thread;
    uint64_t serial, frames[128];
    unsigned nframes;
    struct loaded_library *loading;
};
struct reference {
    Ref ref;
    uint32_t generation;
    jobjectRefType kind;
    Thread *owner;
    uint64_t serial;
    size_t pin;
};
struct lease { const void *ptr; void *allocated; Ref ref; size_t pin; struct lease *next; };
struct loaded_library {
    struct henge_image *image; struct loaded_library *next;
    enum { LIBRARY_LOADING, LIBRARY_READY, LIBRARY_FAILED } status; /* images cannot be unloaded, so failure sticks */
    Thread *owner;
    struct registration *registrations;
};
struct jni_state {
    const struct JNIInvokeInterface *functions;
    VM *vm;
    struct reference *refs;
    size_t nrefs, cap;
    struct lease *leases;
    struct loaded_library *libraries;
};

extern const struct JNINativeInterface vm_jni_functions; /* jni.c */

static inline struct jni_state *jni_state(VM *vm) { return vm->jni; }
static inline int jni_version_supported(jint version)
{
    return version == JNI_VERSION_1_2 || version == JNI_VERSION_1_4 || version == JNI_VERSION_1_6;
}
_Noreturn void jni_fatal(const char *message); /* misuse that ART would abort on */

struct reference *jni_ref_cell(Thread *t, jobject object); /* NULL for null; aborts on a stale token */
Ref jni_ref(Thread *t, jobject object);
jobject jni_new_ref(Thread *t, Ref object, jobjectRefType kind);
jobject jni_local(Thread *t, Ref object);
void jni_delete_ref(Thread *t, jobject object, jobjectRefType kind);

jint jni_push_frame(Thread *t, jint capacity);
Ref jni_pop_frame(Thread *t, Ref result); /* returns result, whose local reference is gone */
void jni_drop_locals(Thread *t, uint64_t mark); /* local references newer than mark; 0 = all */

/* ptr is what native code will release; allocated (or NULL) is freed then. */
struct lease *jni_lease(Thread *t, Ref r, const void *ptr, void *allocated);
void jni_release(Thread *t, Ref r, const void *ptr, int keep);

#endif
