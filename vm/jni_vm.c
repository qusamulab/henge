/* JavaVM: the invocation interface, each thread's JNIEnv, and the lifetime of the JNI state. */
#include "jni_internal.h"
#include "henge/henge.h"

#include <stdlib.h>

void *vm_jni_env(Thread *t)
{
    if (!t->jni_env) {
        struct local_env *e = calloc(1, sizeof *e);
        if (!e) jni_fatal("out of memory creating JNIEnv");
        e->functions = &vm_jni_functions; e->thread = t; t->jni_env = e;
    }
    return t->jni_env;
}
void *vm_java_vm(VM *vm) { return jni_state(vm); }

/* ---- the invocation interface (JavaVM functions) ---- */

static jint v_GetEnv(JavaVM *java_vm, void **out, jint version)
{
    struct jni_state *s = (void *)java_vm;
    if (!out) return JNI_ERR;
    *out = NULL;
    if (!jni_version_supported(version)) return JNI_EVERSION;
    pthread_mutex_lock(&s->vm->lock);
    for (Thread *t = s->vm->threads; t; t = t->next) if (!t->jni_detached && pthread_equal(t->pthread, pthread_self())) {
        *out = vm_jni_env(t); pthread_mutex_unlock(&s->vm->lock); return JNI_OK;
    }
    pthread_mutex_unlock(&s->vm->lock);
    return JNI_EDETACHED;
}
static jint v_Attach(JavaVM *java_vm, JNIEnv **out, void *args)
{
    struct jni_state *s = (void *)java_vm;
    JavaVMAttachArgs *a = args;
    if (!out) return JNI_ERR;
    if (a && !jni_version_supported(a->version)) return JNI_EVERSION;
    pthread_mutex_lock(&s->vm->lock);
    Thread *t = vm_attach_thread(s->vm);
    *out = vm_jni_env(t);
    pthread_mutex_unlock(&s->vm->lock);
    return JNI_OK;
}
static jint v_Detach(JavaVM *java_vm)
{
    struct jni_state *s = (void *)java_vm;
    pthread_mutex_lock(&s->vm->lock);
    Thread **link = &s->vm->threads;
    while (*link && ((*link)->jni_detached || !pthread_equal((*link)->pthread, pthread_self()))) link = &(*link)->next;
    Thread *t = *link;
    if (!t) { pthread_mutex_unlock(&s->vm->lock); return JNI_EDETACHED; }
    if (t == s->vm->main_thread || t->depth || t->lock_depth) { pthread_mutex_unlock(&s->vm->lock); return JNI_ERR; }
    jni_drop_locals(t, 0);
    *link = t->next;
    free(t->jni_env); free(t->stack); free(t);
    pthread_mutex_unlock(&s->vm->lock);
    return JNI_OK;
}
static jint v_Destroy(JavaVM *vm) { (void)vm; return JNI_ERR; /* lifetime belongs to vm_host */ }
static const struct JNIInvokeInterface invoke_functions = {
    .DestroyJavaVM = v_Destroy, .AttachCurrentThread = v_Attach, .DetachCurrentThread = v_Detach,
    .GetEnv = v_GetEnv, .AttachCurrentThreadAsDaemon = v_Attach,
};

/* ---- lifetime ---- */

int vm_jni_init(VM *vm)
{
    struct jni_state *s = calloc(1, sizeof *s);
    if (!s) return -1;
    s->functions = &invoke_functions; s->vm = vm; vm->jni = s;
    henge_jni_bind(s, vm_jni_env(vm_main_thread(vm)));
    return 0;
}
void vm_jni_destroy(VM *vm)
{
    struct jni_state *s = jni_state(vm); if (!s) return;
    henge_jni_bind(NULL, NULL);
    while (s->leases) { struct lease *l = s->leases; s->leases = l->next; free(l->allocated); free(l); }
    while (s->libraries) { struct loaded_library *l = s->libraries; s->libraries = l->next; free(l); }
    for (Thread *t = vm->threads; t; t = t->next) { free(t->jni_env); t->jni_env = NULL; }
    free(s->refs); free(s); vm->jni = NULL;
}
