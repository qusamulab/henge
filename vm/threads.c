/* Threads: the global lock, parking, Java monitors, and java.lang.Thread on pthreads.
 *
 * One thread interprets at a time. The lock changes hands at safepoints (backward branches and calls,
 * vm_safepoint) and around anything that blocks (vm_suspend / vm_resume), so Java methods without loops
 * or calls are atomic. All state here is protected by the lock. */
#include "threads.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define YIELD_INTERVAL 1000          /* contended safepoints between handing the lock over */
#define JAVA_STACK_BYTES (8u << 20)  /* native stack; only touched pages cost memory */
#define MAX_THREAD_ID ((1u << OBJ_OWNER_BITS) - 1)
#define MAX_LOCK_COUNT ((1u << OBJ_COUNT_BITS) - 1)

/* ---- the global lock ---- */

void vm_lock_init(VM *vm)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    /* Unlocking hands over to the longest waiter; first-fit would let a busy thread starve the rest. */
    pthread_mutexattr_setpolicy_np(&attr, PTHREAD_MUTEX_POLICY_FAIRSHARE_NP);
    pthread_mutex_init(&vm->lock, &attr);
    pthread_mutexattr_destroy(&attr);
}

void vm_lock(VM *vm)
{
    if (pthread_mutex_trylock(&vm->lock) == 0) return;
    atomic_fetch_add_explicit(&vm->lock_waiters, 1, memory_order_relaxed); /* asks the owner to yield */
    pthread_mutex_lock(&vm->lock);
    atomic_fetch_sub_explicit(&vm->lock_waiters, 1, memory_order_relaxed);
}
void vm_unlock(VM *vm) { pthread_mutex_unlock(&vm->lock); }

void vm_enter(Thread *t) { if (!t->lock_depth++) vm_lock(t->vm); }
void vm_leave(Thread *t) { if (!--t->lock_depth) vm_unlock(t->vm); }
unsigned vm_suspend(Thread *t)
{
    unsigned depth = t->lock_depth;
    t->lock_depth = 0;
    if (depth) vm_unlock(t->vm);
    return depth;
}
void vm_resume(Thread *t, unsigned depth)
{
    if (depth) vm_lock(t->vm);
    t->lock_depth = depth;
}

void vm_safepoint(Thread *t)
{
    VM *vm = t->vm;
    if (vm->gc_wanted) vm_gc(t);
    if (vm_thread_stopping(t)) { t->exception = vm->stop_error; return; }
    if (atomic_load_explicit(&vm->lock_waiters, memory_order_relaxed) && ++t->yield_ticks >= YIELD_INTERVAL) {
        t->yield_ticks = 0;
        vm_resume(t, vm_suspend(t));
        if (vm_thread_stopping(t)) t->exception = vm->stop_error;
    }
}

/* ---- thread records ---- */

Thread *vm_new_thread(VM *vm)
{
    uint32_t id = 1;
    for (Thread *t = vm->threads; t;) { /* the lowest free id */
        if (t->id == id) { id++; t = vm->threads; } else t = t->next;
    }
    if (id > MAX_THREAD_ID) return NULL;
    Thread *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->stack = malloc((size_t)VM_STACK_WORDS * 4);
    if (!t->stack) { free(t); return NULL; }
    t->vm = vm;
    t->id = id;
    t->sp = t->stack;
    t->stack_end = t->stack + VM_STACK_WORDS;
    pthread_mutex_init(&t->park_lock, NULL);
    pthread_cond_init(&t->park_cond, NULL);
    t->next = vm->threads;
    vm->threads = t;
    return t;
}

void vm_free_thread(Thread *t)
{
    pthread_cond_destroy(&t->park_cond);
    pthread_mutex_destroy(&t->park_lock);
    free(t->jni_env);
    free(t->stack);
    free(t);
}

Thread *vm_current_thread(VM *vm)
{
    for (Thread *t = vm->threads; t; t = t->next)
        if (!t->jni_detached && t->pthread && pthread_equal(t->pthread, pthread_self())) return t;
    return NULL;
}

Thread *vm_attach_thread(VM *vm)
{
    Thread *t = vm_current_thread(vm);
    if (!t && (t = vm_new_thread(vm))) t->pthread = pthread_self();
    return t;
}

static void release_monitors(Thread *t);

void vm_unlink_thread(Thread *t)
{
    release_monitors(t);
    Thread **link = &t->vm->threads;
    while (*link != t) link = &(*link)->next;
    *link = t->next;
}

/* ---- parking ---- */

static int64_t now_ns(void) { return (int64_t)clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }

/* A wakeup that comes before the park is kept. Callers loop: wakeups may also be spurious. */
static void park(Thread *t, int64_t ns)
{
    unsigned depth = vm_suspend(t);
    pthread_mutex_lock(&t->park_lock);
    if (ns < 0) {
        while (!t->permit) pthread_cond_wait(&t->park_cond, &t->park_lock);
    } else if (!t->permit) {
        struct timespec timeout = {ns / 1000000000, ns % 1000000000};
        pthread_cond_timedwait_relative_np(&t->park_cond, &t->park_lock, &timeout);
    }
    t->permit = 0;
    pthread_mutex_unlock(&t->park_lock);
    vm_resume(t, depth);
}

static void unpark(Thread *t)
{
    pthread_mutex_lock(&t->park_lock);
    t->permit = 1;
    pthread_cond_signal(&t->park_cond);
    pthread_mutex_unlock(&t->park_lock);
}

static void unpark_all(VM *vm) { for (Thread *t = vm->threads; t; t = t->next) unpark(t); }

/* The end of a wait of ms milliseconds (0 = never, as INT64_MAX). */
static int64_t deadline_after(int64_t ms)
{
    int64_t now = now_ns();
    return ms <= 0 || ms > (INT64_MAX - now) / 1000000 ? INT64_MAX : now + ms * 1000000;
}
static void park_until(Thread *t, int64_t deadline)
{
    int64_t left = deadline - now_ns();
    if (deadline == INT64_MAX) park(t, -1);
    else if (left > 0) park(t, left);
}

static int throw_interrupted(Thread *t)
{
    t->interrupted = 0;
    vm_throw(t, "Ljava/lang/InterruptedException;", NULL);
    return -1;
}

void vm_sleep(Thread *t, int64_t ms)
{
    int64_t deadline = ms > 0 ? deadline_after(ms) : 0;
    for (;;) {
        if (vm_thread_stopping(t)) { t->exception = t->vm->stop_error; return; }
        if (t->interrupted) { throw_interrupted(t); return; }
        if (now_ns() >= deadline) return;
        park_until(t, deadline);
    }
}

/* ---- monitors: owner and count live in the object header, waiters in one short list ---- */

struct wait_node {
    Thread *t;
    Ref object;
    int in_wait;   /* in Object.wait, rather than entering */
    int notified;
    struct wait_node *next;
};

static void add_waiter(VM *vm, struct wait_node *n)
{
    struct wait_node **tail = &vm->waiters;
    while (*tail) tail = &(*tail)->next;
    *tail = n;
}
static void remove_waiter(VM *vm, struct wait_node *n)
{
    struct wait_node **link = &vm->waiters;
    while (*link != n) link = &(*link)->next;
    *link = n->next;
}
static void wake_entrant(VM *vm, Ref object)
{
    for (struct wait_node *n = vm->waiters; n; n = n->next)
        if (n->object == object && !n->in_wait) { unpark(n->t); return; }
}

/* Takes a monitor nobody else owns, or waits for it, then sets its count. */
static int acquire(Thread *t, Ref r, unsigned count)
{
    Object *o = vm_obj(t->vm, r);
    if (o->lock_owner) {
        struct wait_node node = {.t = t, .object = r};
        add_waiter(t->vm, &node);
        while (o->lock_owner && !vm_thread_stopping(t)) park(t, -1);
        remove_waiter(t->vm, &node);
        if (o->lock_owner || vm_thread_stopping(t)) {
            /* The wakeup may have been meant for the next in line. */
            if (!o->lock_owner) wake_entrant(t->vm, r);
            t->exception = t->vm->stop_error;
            return -1;
        }
    }
    o->lock_owner = t->id;
    o->lock_count = count;
    t->monitors++;
    return 0;
}

static void release(Thread *t, Ref r)
{
    Object *o = vm_obj(t->vm, r);
    o->lock_owner = o->lock_count = 0;
    t->monitors--;
    wake_entrant(t->vm, r);
}

int vm_monitor_enter(Thread *t, Ref r)
{
    Object *o = vm_obj(t->vm, r);
    if (o->lock_owner != t->id) return acquire(t, r, 1);
    if (o->lock_count == MAX_LOCK_COUNT) {
        vm_throw(t, "Ljava/lang/IllegalMonitorStateException;", "monitor entered too often");
        return -1;
    }
    o->lock_count++;
    return 0;
}

static int check_owner(Thread *t, Ref r)
{
    if (vm_obj(t->vm, r)->lock_owner == t->id) return 0;
    vm_throw(t, "Ljava/lang/IllegalMonitorStateException;", "the current thread does not own the monitor");
    return -1;
}

int vm_monitor_exit(Thread *t, Ref r)
{
    if (check_owner(t, r) != 0) return -1;
    Object *o = vm_obj(t->vm, r);
    if (o->lock_count > 1) o->lock_count--;
    else release(t, r);
    return 0;
}

void vm_monitor_wait(Thread *t, Ref r, int64_t ms)
{
    if (check_owner(t, r) != 0) return;
    if (ms < 0) { vm_throw(t, "Ljava/lang/IllegalArgumentException;", "negative timeout"); return; }
    if (t->interrupted) { throw_interrupted(t); return; }
    int64_t deadline = deadline_after(ms);
    unsigned count = vm_obj(t->vm, r)->lock_count;
    struct wait_node node = {.t = t, .object = r, .in_wait = 1};
    add_waiter(t->vm, &node);
    release(t, r);
    while (!node.notified && !t->interrupted && !vm_thread_stopping(t) && now_ns() < deadline) park_until(t, deadline);
    remove_waiter(t->vm, &node);
    if (acquire(t, r, count) == 0 && !node.notified && t->interrupted) throw_interrupted(t);
}

void vm_monitor_notify(Thread *t, Ref r, int all)
{
    if (check_owner(t, r) != 0) return;
    for (struct wait_node *n = t->vm->waiters; n; n = n->next) {
        if (n->object != r || !n->in_wait || n->notified) continue;
        n->notified = 1;
        unpark(n->t);
        if (!all) return;
    }
}

/* A thread that ends while it owns monitors (it was stopped, or a native thread detached). */
static void release_monitors(Thread *t)
{
    VM *vm = t->vm;
    for (Ref r = 1; t->monitors && r < vm->table_size; r++) {
        Object *o = vm_obj(vm, r);
        if (o && o->lock_owner == t->id) release(t, r);
    }
}

/* ---- class initialization by another thread ---- */

void vm_await_class(Thread *t, Class *c)
{
    t->vm->class_waiters++;
    while (c->state == 2 && !vm_thread_stopping(t)) park(t, -1);
    t->vm->class_waiters--;
}
void vm_class_ready(VM *vm) { if (vm->class_waiters) unpark_all(vm); }

/* ---- java.lang.Thread ---- */

/* Joins threads that have left the VM. They no longer hold the lock, so this does not block. */
static void reap(VM *vm)
{
    while (vm->finished) {
        Thread *t = vm->finished;
        vm->finished = t->next;
        pthread_join(t->pthread, NULL);
        vm_free_thread(t);
    }
}

static void *java_main(void *arg)
{
    Thread *t = arg;
    VM *vm = t->vm;
    vm_enter(t);
    t->pthread = pthread_self();
    Class *cls = vm_obj(vm, t->thread_obj)->cls;
    vm_invoke(t, vm_find_method(cls, "henge_run", "()V"), (uint32_t[]){t->thread_obj});
    t->exception = 0;
    vm_jni_thread_exit(t);
    vm_unlink_thread(t);
    t->next = vm->finished;
    vm->finished = t;
    if (vm->stop_waiter) unpark(vm->stop_waiter);
    vm_leave(t);
    return NULL;
}

int vm_start_java_thread(Thread *self, Ref thread_obj)
{
    VM *vm = self->vm;
    reap(vm);
    Thread *t = vm->stopping ? NULL : vm_new_thread(vm);
    if (!t) return -1;
    t->java = 1;
    t->thread_obj = thread_obj; /* a GC root from here on */
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, JAVA_STACK_BYTES);
    /* The new thread waits for the lock this one holds, so pthread is set before anyone reads it. */
    int rc = pthread_create(&t->pthread, &attr, java_main, t);
    pthread_attr_destroy(&attr);
    if (rc != 0) { vm_unlink_thread(t); vm_free_thread(t); return -1; }
    return 0;
}

static Thread *thread_for(VM *vm, Ref thread_obj)
{
    for (Thread *t = vm->threads; t; t = t->next) if (t->thread_obj == thread_obj) return t;
    return NULL;
}

void vm_interrupt(VM *vm, Ref thread_obj)
{
    Thread *t = thread_for(vm, thread_obj);
    if (!t) return;
    t->interrupted = 1;
    unpark(t);
}
int vm_is_interrupted(VM *vm, Ref thread_obj)
{
    Thread *t = thread_for(vm, thread_obj);
    return t && t->interrupted;
}

int vm_stop_java_threads(Thread *self, int timeout_ms)
{
    VM *vm = self->vm;
    vm_enter(self);
    int64_t deadline = deadline_after(timeout_ms);
    vm->stopping = 1;
    vm->stop_waiter = self;
    int running;
    for (;;) {
        running = 0;
        for (Thread *t = vm->threads; t; t = t->next)
            if (t->java) { running++; unpark(t); }
        if (!running || now_ns() >= deadline) break;
        park_until(self, deadline);
    }
    vm->stop_waiter = NULL;
    reap(vm);
    vm_leave(self);
    return running;
}
