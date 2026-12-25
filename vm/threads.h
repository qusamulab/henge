/* Threads and the global lock (threads.c) and monitors (monitors.c). Everything needs the lock unless noted. */
#ifndef HENGE_THREADS_H
#define HENGE_THREADS_H

#include "vm.h"

void vm_lock_init(VM *vm);
void vm_lock(VM *vm); /* for threads without a Thread; others use vm_enter */
void vm_unlock(VM *vm);

Thread *vm_new_thread(VM *vm); /* linked; the caller sets pthread. NULL when out of memory or ids */
Thread *vm_current_thread(VM *vm); /* NULL if the calling thread is not attached */
void vm_unlink_thread(Thread *t); /* releases its monitors too */
void vm_free_thread(Thread *t);

/* Java-created threads unwind without running handlers once the VM is stopping. */
static inline int vm_thread_stopping(const Thread *t) { return t->java && t->vm->stopping; }

/* Parking releases the lock and blocks the calling thread until it is unparked. A wakeup that comes
 * before the park is kept. Callers loop: wakeups may also be spurious. */
void vm_park(Thread *t, int64_t ns); /* ns < 0 = no timeout */
void vm_park_until(Thread *t, int64_t deadline);
void vm_unpark(Thread *t);
int64_t vm_now_ns(void);
int64_t vm_deadline_after(int64_t ms); /* 0 = never, as INT64_MAX */
int vm_throw_interrupted(Thread *t);   /* clears the flag; always -1 */

void vm_sleep(Thread *t, int64_t ms); /* may throw InterruptedException */

/* These return -1 with an exception pending. The object must be rooted and not null. */
int vm_monitor_enter(Thread *t, Ref r);
int vm_monitor_exit(Thread *t, Ref r);
void vm_monitor_wait(Thread *t, Ref r, int64_t ms); /* 0 = until notified */
void vm_monitor_notify(Thread *t, Ref r, int all);
/* For a thread that ends while it owns monitors (it was stopped, or a native thread detached). */
void vm_release_monitors(Thread *t);

void vm_await_class(Thread *t, Class *c); /* until another thread has initialized c */
void vm_class_ready(VM *vm);

int vm_start_java_thread(Thread *self, Ref thread_obj); /* -1 if it could not be created */
void vm_interrupt(VM *vm, Ref thread_obj);
int vm_is_interrupted(VM *vm, Ref thread_obj);

#endif
