/* Shared by host.c (the public API and the host thread) and host_activity.c (the Activity it runs). */
#ifndef HENGE_HOST_INTERNAL_H
#define HENGE_HOST_INTERNAL_H

#include "../vm.h"
#include "henge/vm_host.h"
#include "../../runtime/android.h"

#include <pthread.h>
#include <stdatomic.h>

#define HOST_EVENT_QUEUE 256

struct host_event {
    enum { HOST_TOUCH, HOST_KEY, HOST_PAD_BUTTON, HOST_PAD_AXES } kind;
    int phase; /* a touch: enum henge_touch_phase; a key or button: 1 = down */
    int id;    /* the finger or the key code */
    int pad;
    float x, y, axes[HENGE_PAD_AXES];
};

struct vm_host {
    struct vm_host_opts opts;
    pthread_t thread;
    pthread_mutex_t lock; /* guards the start result and the queue */
    pthread_cond_t started;
    int start_done, start_ok;
    char start_err[256];
    atomic_int stop;
    atomic_int running;
    struct host_event queue[HOST_EVENT_QUEUE];
    int qhead, qtail;
    struct ANativeWindow window;
    atomic_int width, height;
    int retained; /* native libraries can keep JavaVM/window pointers until process exit */
};

/* host.c, for the host thread */
void host_log(vm_host *h, int prio, const char *tag, const char *msg);
void host_start_result(vm_host *h, int ok, const char *err); /* what vm_host_start is waiting for */
int host_next_event(vm_host *h, struct host_event *event);

/* host_activity.c: runs the APK's launcher Activity until it finishes or h->stop is set. */
void host_run_activity(vm_host *h);

#endif
