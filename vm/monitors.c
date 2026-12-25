/* Java monitors. The owner and the count live in the object header, waiters in one short list
 * (vm->waiters). All state here is protected by the global lock. */
#include "threads.h"

#define MAX_LOCK_COUNT ((1u << OBJ_COUNT_BITS) - 1)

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
        if (n->object == object && !n->in_wait) { vm_unpark(n->t); return; }
}

/* Takes a monitor nobody else owns, or waits for it, then sets its count. */
static int acquire(Thread *t, Ref r, unsigned count)
{
    Object *o = vm_obj(t->vm, r);
    if (o->lock_owner) {
        struct wait_node node = {.t = t, .object = r};
        add_waiter(t->vm, &node);
        while (o->lock_owner && !vm_thread_stopping(t)) vm_park(t, -1);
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
    if (t->interrupted) { vm_throw_interrupted(t); return; }
    int64_t deadline = vm_deadline_after(ms);
    unsigned count = vm_obj(t->vm, r)->lock_count;
    struct wait_node node = {.t = t, .object = r, .in_wait = 1};
    add_waiter(t->vm, &node);
    release(t, r);
    while (!node.notified && !t->interrupted && !vm_thread_stopping(t) && vm_now_ns() < deadline) vm_park_until(t, deadline);
    remove_waiter(t->vm, &node);
    if (acquire(t, r, count) == 0 && !node.notified && t->interrupted) vm_throw_interrupted(t);
}

void vm_monitor_notify(Thread *t, Ref r, int all)
{
    if (check_owner(t, r) != 0) return;
    for (struct wait_node *n = t->vm->waiters; n; n = n->next) {
        if (n->object != r || !n->in_wait || n->notified) continue;
        n->notified = 1;
        vm_unpark(n->t);
        if (!all) return;
    }
}

void vm_release_monitors(Thread *t)
{
    VM *vm = t->vm;
    for (Ref r = 1; t->monitors && r < vm->table_size; r++) {
        Object *o = vm_obj(vm, r);
        if (o && o->lock_owner == t->id) release(t, r);
    }
}
