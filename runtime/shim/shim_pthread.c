/* bionic compatibility shim: pthreads.
 *
 * bionic's pthread_mutex_t (40 bytes), pthread_cond_t (48), pthread_rwlock_t (56) and
 * pthread_attr_t (56) are smaller than Darwin's, and Android code embeds them in its own structs,
 * so Darwin objects can't live inside them. Instead the first word holds a pointer to a
 * heap-allocated Darwin object, created lazily on first use (research/abi-differences.md §3).
 * bionic's static initializers are all small constants (0, or the mutex type in bits 14-15), so a
 * word below 0x10000 means "not created yet". Return codes are Linux errno values.
 */
#define _DARWIN_C_SOURCE
#include "../linux.h"
#include "../shim.h"

#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

#define NOT_CREATED_BELOW 0x10000u
#define BIONIC_MUTEX_NORMAL 0
#define BIONIC_MUTEX_RECURSIVE 1
#define BIONIC_MUTEX_ERRORCHECK 2
#define BIONIC_DETACHED 1
#define STACK_DEFAULT ((size_t)1 << 20) /* bionic default; Darwin's 512 KiB is too small for games */

/* A pthread return code: Darwin errno value to Linux's, 0 stays 0. */
static int lx(int darwin_err)
{
    return darwin_err ? hr_errno_to_linux(darwin_err) : 0;
}

/* ---- mutex ---- */

static int darwin_mutex_type(int bionic_type)
{
    switch (bionic_type) {
    case BIONIC_MUTEX_RECURSIVE: return PTHREAD_MUTEX_RECURSIVE;
    case BIONIC_MUTEX_ERRORCHECK: return PTHREAD_MUTEX_ERRORCHECK;
    default: return PTHREAD_MUTEX_NORMAL;
    }
}

static pthread_mutex_t *mutex_new(int bionic_type)
{
    pthread_mutex_t *m = calloc(1, sizeof *m);
    pthread_mutexattr_t a;
    if (!m)
        return NULL;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, darwin_mutex_type(bionic_type));
    pthread_mutex_init(m, &a);
    pthread_mutexattr_destroy(&a);
    return m;
}

/* The Darwin mutex behind a bionic one, creating it on first use. */
static pthread_mutex_t *mutex_get(uint64_t *slot)
{
    uint64_t v = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    if (v >= NOT_CREATED_BELOW)
        return (pthread_mutex_t *)v;
    pthread_mutex_t *m = mutex_new((int)((v >> 14) & 3)); /* PTHREAD_*_MUTEX_INITIALIZER carries the type */
    if (!m)
        return NULL;
    if (__atomic_compare_exchange_n(slot, &v, (uint64_t)(uintptr_t)m, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        return m;
    pthread_mutex_destroy(m);
    free(m);
    return (pthread_mutex_t *)v; /* lost the race: v is the winner's object */
}

static int shim_mutexattr_init(int *attr)
{
    *attr = BIONIC_MUTEX_NORMAL;
    return 0;
}

static int shim_mutexattr_destroy(int *attr)
{
    (void)attr;
    return 0;
}

static int shim_mutexattr_settype(int *attr, int type)
{
    if (type < BIONIC_MUTEX_NORMAL || type > BIONIC_MUTEX_ERRORCHECK)
        return L_EINVAL;
    *attr = type;
    return 0;
}

static int shim_mutexattr_gettype(const int *attr, int *type)
{
    *type = *attr;
    return 0;
}

static int shim_mutex_init(uint64_t *slot, const int *attr)
{
    pthread_mutex_t *m = mutex_new(attr ? *attr : BIONIC_MUTEX_NORMAL);
    if (!m)
        return L_ENOMEM;
    __atomic_store_n(slot, (uint64_t)(uintptr_t)m, __ATOMIC_RELEASE);
    return 0;
}

static int shim_mutex_destroy(uint64_t *slot)
{
    uint64_t v = __atomic_exchange_n(slot, 0, __ATOMIC_ACQ_REL);
    if (v >= NOT_CREATED_BELOW) {
        pthread_mutex_destroy((pthread_mutex_t *)v);
        free((void *)v);
    }
    return 0;
}

static int shim_mutex_lock(uint64_t *slot)
{
    pthread_mutex_t *m = mutex_get(slot);
    return m ? lx(pthread_mutex_lock(m)) : L_ENOMEM;
}

static int shim_mutex_trylock(uint64_t *slot)
{
    pthread_mutex_t *m = mutex_get(slot);
    return m ? lx(pthread_mutex_trylock(m)) : L_ENOMEM;
}

static int shim_mutex_unlock(uint64_t *slot)
{
    pthread_mutex_t *m = mutex_get(slot);
    return m ? lx(pthread_mutex_unlock(m)) : L_ENOMEM;
}

/* ---- condition variable ---- */

static pthread_cond_t *cond_get(uint64_t *slot)
{
    uint64_t v = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    if (v >= NOT_CREATED_BELOW)
        return (pthread_cond_t *)v;
    pthread_cond_t *c = calloc(1, sizeof *c);
    if (!c)
        return NULL;
    pthread_cond_init(c, NULL);
    if (__atomic_compare_exchange_n(slot, &v, (uint64_t)(uintptr_t)c, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        return c;
    pthread_cond_destroy(c);
    free(c);
    return (pthread_cond_t *)v;
}

static int shim_cond_init(uint64_t *slot, const void *attr)
{
    (void)attr; /* only pthread_condattr_setclock matters, and Darwin has no equivalent */
    *slot = 0;
    return cond_get(slot) ? 0 : L_ENOMEM;
}

static int shim_cond_destroy(uint64_t *slot)
{
    uint64_t v = __atomic_exchange_n(slot, 0, __ATOMIC_ACQ_REL);
    if (v >= NOT_CREATED_BELOW) {
        pthread_cond_destroy((pthread_cond_t *)v);
        free((void *)v);
    }
    return 0;
}

static int shim_cond_signal(uint64_t *slot)
{
    pthread_cond_t *c = cond_get(slot);
    return c ? lx(pthread_cond_signal(c)) : L_ENOMEM;
}

static int shim_cond_broadcast(uint64_t *slot)
{
    pthread_cond_t *c = cond_get(slot);
    return c ? lx(pthread_cond_broadcast(c)) : L_ENOMEM;
}

static int shim_cond_wait(uint64_t *cslot, uint64_t *mslot)
{
    pthread_cond_t *c = cond_get(cslot);
    pthread_mutex_t *m = mutex_get(mslot);
    return c && m ? lx(pthread_cond_wait(c, m)) : L_ENOMEM;
}

/* abstime is CLOCK_REALTIME, as in bionic's default. */
static int shim_cond_timedwait(uint64_t *cslot, uint64_t *mslot, const struct timespec *abstime)
{
    pthread_cond_t *c = cond_get(cslot);
    pthread_mutex_t *m = mutex_get(mslot);
    return c && m ? lx(pthread_cond_timedwait(c, m, abstime)) : L_ENOMEM;
}

/* ---- read-write lock ---- */

static pthread_rwlock_t *rw_get(uint64_t *slot)
{
    uint64_t v = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    if (v >= NOT_CREATED_BELOW)
        return (pthread_rwlock_t *)v;
    pthread_rwlock_t *l = calloc(1, sizeof *l);
    if (!l)
        return NULL;
    pthread_rwlock_init(l, NULL);
    if (__atomic_compare_exchange_n(slot, &v, (uint64_t)(uintptr_t)l, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        return l;
    pthread_rwlock_destroy(l);
    free(l);
    return (pthread_rwlock_t *)v;
}

static int shim_rw_init(uint64_t *slot, const void *attr)
{
    (void)attr;
    *slot = 0;
    return rw_get(slot) ? 0 : L_ENOMEM;
}

static int shim_rw_destroy(uint64_t *slot)
{
    uint64_t v = __atomic_exchange_n(slot, 0, __ATOMIC_ACQ_REL);
    if (v >= NOT_CREATED_BELOW) {
        pthread_rwlock_destroy((pthread_rwlock_t *)v);
        free((void *)v);
    }
    return 0;
}

#define RW_OP(fn, call)                      \
    static int fn(uint64_t *slot)            \
    {                                        \
        pthread_rwlock_t *l = rw_get(slot);  \
        return l ? lx(call(l)) : L_ENOMEM;   \
    }
RW_OP(shim_rw_rdlock, pthread_rwlock_rdlock)
RW_OP(shim_rw_wrlock, pthread_rwlock_wrlock)
RW_OP(shim_rw_tryrdlock, pthread_rwlock_tryrdlock)
RW_OP(shim_rw_trywrlock, pthread_rwlock_trywrlock)
RW_OP(shim_rw_unlock, pthread_rwlock_unlock)

/* ---- thread attributes and threads ---- */

static pthread_attr_t *attr_get(uint64_t *slot)
{
    return *slot >= NOT_CREATED_BELOW ? (pthread_attr_t *)*slot : NULL;
}

static int shim_attr_init(uint64_t *slot)
{
    pthread_attr_t *a = calloc(1, sizeof *a);
    if (!a)
        return L_ENOMEM;
    pthread_attr_init(a);
    pthread_attr_setstacksize(a, STACK_DEFAULT);
    *slot = (uint64_t)(uintptr_t)a;
    return 0;
}

static int shim_attr_destroy(uint64_t *slot)
{
    pthread_attr_t *a = attr_get(slot);
    if (a) {
        pthread_attr_destroy(a);
        free(a);
    }
    *slot = 0;
    return 0;
}

static int shim_attr_setdetachstate(uint64_t *slot, int state)
{
    pthread_attr_t *a = attr_get(slot);
    if (!a)
        return L_EINVAL;
    return lx(pthread_attr_setdetachstate(a, state == BIONIC_DETACHED ? PTHREAD_CREATE_DETACHED
                                                                      : PTHREAD_CREATE_JOINABLE));
}

static int shim_attr_setstacksize(uint64_t *slot, size_t size)
{
    pthread_attr_t *a = attr_get(slot);
    return a ? lx(pthread_attr_setstacksize(a, size)) : L_EINVAL;
}

static int shim_attr_getstacksize(const uint64_t *slot, size_t *size)
{
    const pthread_attr_t *a = *slot >= NOT_CREATED_BELOW ? (const pthread_attr_t *)*slot : NULL;
    return a ? lx(pthread_attr_getstacksize(a, size)) : L_EINVAL;
}

/* bionic's pthread_t is an unsigned long, Darwin's a pointer: same size, same value. */
static int shim_pthread_create(uint64_t *thread, uint64_t *attr, void *(*start)(void *), void *arg)
{
    pthread_attr_t local, *a = attr ? attr_get(attr) : NULL;
    if (!a) {
        pthread_attr_init(&local);
        pthread_attr_setstacksize(&local, STACK_DEFAULT);
        a = &local;
    }
    pthread_t t;
    int e = pthread_create(&t, a, start, arg);
    if (a == &local)
        pthread_attr_destroy(&local);
    if (e)
        return lx(e);
    *thread = (uint64_t)(uintptr_t)t;
    return 0;
}

static uint64_t shim_pthread_self(void)
{
    return (uint64_t)(uintptr_t)pthread_self();
}

static int shim_pthread_join(uint64_t t, void **ret)
{
    return lx(pthread_join((pthread_t)(uintptr_t)t, ret));
}

static int shim_pthread_detach(uint64_t t)
{
    return lx(pthread_detach((pthread_t)(uintptr_t)t));
}

static int shim_pthread_equal(uint64_t a, uint64_t b)
{
    return a == b;
}

/* ---- thread-specific keys and once ---- */

/* bionic's pthread_key_t is an int; Darwin's an unsigned long that stays small. */
static int shim_key_create(int *key, void (*dtor)(void *))
{
    pthread_key_t k;
    int e = pthread_key_create(&k, dtor);
    if (!e) *key = (int)k;
    return lx(e);
}

static int shim_key_delete(int key) { return lx(pthread_key_delete((pthread_key_t)key)); }
static void *shim_getspecific(int key) { return pthread_getspecific((pthread_key_t)key); }
static int shim_setspecific(int key, const void *v) { return lx(pthread_setspecific((pthread_key_t)key, v)); }

/* bionic's pthread_once_t is an int, 0 = not run. */
static int shim_once(int *once, void (*fn)(void))
{
    int expected = 0;
    if (__atomic_compare_exchange_n(once, &expected, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        fn();
        __atomic_store_n(once, 2, __ATOMIC_RELEASE);
        return 0;
    }
    while (__atomic_load_n(once, __ATOMIC_ACQUIRE) != 2)
        sched_yield();
    return 0;
}

#define E HR_SHIM
const struct hr_shim_entry hr_shim_pthread[] = {
    E("pthread_mutexattr_init", shim_mutexattr_init),
    E("pthread_mutexattr_destroy", shim_mutexattr_destroy),
    E("pthread_mutexattr_settype", shim_mutexattr_settype),
    E("pthread_mutexattr_gettype", shim_mutexattr_gettype),
    E("pthread_mutex_init", shim_mutex_init),
    E("pthread_mutex_destroy", shim_mutex_destroy),
    E("pthread_mutex_lock", shim_mutex_lock),
    E("pthread_mutex_trylock", shim_mutex_trylock),
    E("pthread_mutex_unlock", shim_mutex_unlock),
    E("pthread_cond_init", shim_cond_init),
    E("pthread_cond_destroy", shim_cond_destroy),
    E("pthread_cond_signal", shim_cond_signal),
    E("pthread_cond_broadcast", shim_cond_broadcast),
    E("pthread_cond_wait", shim_cond_wait),
    E("pthread_cond_timedwait", shim_cond_timedwait),
    E("pthread_attr_init", shim_attr_init),
    E("pthread_attr_destroy", shim_attr_destroy),
    E("pthread_attr_setdetachstate", shim_attr_setdetachstate),
    E("pthread_attr_setstacksize", shim_attr_setstacksize),
    E("pthread_attr_getstacksize", shim_attr_getstacksize),
    E("pthread_create", shim_pthread_create),
    E("pthread_self", shim_pthread_self),
    E("pthread_join", shim_pthread_join),
    E("pthread_detach", shim_pthread_detach),
    E("pthread_equal", shim_pthread_equal),
    E("pthread_key_create", shim_key_create),
    E("pthread_key_delete", shim_key_delete),
    E("pthread_getspecific", shim_getspecific),
    E("pthread_setspecific", shim_setspecific),
    E("pthread_once", shim_once),
    E("pthread_rwlock_init", shim_rw_init),
    E("pthread_rwlock_destroy", shim_rw_destroy),
    E("pthread_rwlock_rdlock", shim_rw_rdlock),
    E("pthread_rwlock_wrlock", shim_rw_wrlock),
    E("pthread_rwlock_tryrdlock", shim_rw_tryrdlock),
    E("pthread_rwlock_trywrlock", shim_rw_trywrlock),
    E("pthread_rwlock_unlock", shim_rw_unlock),
};
#undef E
const size_t hr_shim_pthread_count = sizeof hr_shim_pthread / sizeof hr_shim_pthread[0];
