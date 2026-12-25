/* java.lang.Thread, on the threads of threads.c. */
#include "natives.h"
#include "../threads.h"

#include <stdio.h>
#include <stdlib.h>

NATIVE(thread_sleep) { vm_sleep(t, (int64_t)vm_wide(a)); return 0; }
NATIVE(thread_start) { return vm_start_java_thread(t, a[0]) == 0; }
NATIVE(thread_yield) { (void)a; vm_resume(t, vm_suspend(t)); return 0; }

/* The Thread object of the VM's first thread or of an attached native thread is made on demand. */
static Ref thread_object(Thread *t, Thread *of)
{
    if (!of->thread_obj)
        of->thread_obj = (Ref)vm_call_static(t, "Ljava/lang/Thread;", "henge_attach", "(Z)Ljava/lang/Thread;", (uint32_t[]){of == t->vm->main_thread});
    return of->thread_obj;
}
NATIVE(thread_current) { (void)a; return thread_object(t, t); }
NATIVE(thread_main) { (void)a; return thread_object(t, t->vm->main_thread); }
NATIVE(thread_interrupt) { vm_interrupt(t->vm, a[0]); return 0; }
NATIVE(thread_is_interrupted) { return (uint64_t)vm_is_interrupted(t->vm, a[0]); }
NATIVE(thread_interrupted) { (void)a; int was = t->interrupted; t->interrupted = 0; return (uint64_t)was; }
NATIVE(thread_holds_lock) { if (!a[0]) return (uint64_t)npe(t); return obj(t, a[0])->lock_owner == t->id; }

NATIVE(thread_uncaught)
{
    char *message = vm_string_utf8(t->vm, a[0]);
    if (vm_android_log) vm_android_log(VM_LOG_ERROR, "AndroidRuntime", message);
    else fprintf(stderr, "%s\n", message);
    free(message);
    return 0;
}

void vm_register_thread_natives(VM *vm)
{
#define T(name, proto, fn) R("Ljava/lang/Thread;", name, proto, fn)
    T("nSleep", "(J)V", thread_sleep); T("nStart", "()Z", thread_start); T("yield", "()V", thread_yield);
    T("currentThread", "()Ljava/lang/Thread;", thread_current); T("henge_mainThread", "()Ljava/lang/Thread;", thread_main);
    T("interrupt", "()V", thread_interrupt); T("isInterrupted", "()Z", thread_is_interrupted);
    T("interrupted", "()Z", thread_interrupted); T("holdsLock", "(Ljava/lang/Object;)Z", thread_holds_lock);
    T("nUncaught", "(Ljava/lang/String;)V", thread_uncaught);
#undef T
}
