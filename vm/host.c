/* The VM host's public API: starts one guest on its own thread and queues input for it.
 * What that thread does is in host_activity.c. */
#include "host_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HOST_STACK_BYTES (16u << 20)
#define WINDOW_FORMAT_RGBA_8888 1

static atomic_int g_live; /* stays set when a guest had to be retained */

void host_log(vm_host *h, int prio, const char *tag, const char *msg)
{
    if (h->opts.log) h->opts.log(prio, tag, msg, h->opts.user);
    else fprintf(stderr, "[%s] %s\n", tag, msg);
}

/* ---- starting and stopping ---- */

void host_start_result(vm_host *h, int ok, const char *err)
{
    pthread_mutex_lock(&h->lock);
    h->start_ok = ok;
    if (err) snprintf(h->start_err, sizeof h->start_err, "%s", err);
    h->start_done = 1;
    pthread_cond_broadcast(&h->started);
    pthread_mutex_unlock(&h->lock);
}

static void *host_main(void *arg)
{
    vm_host *h = arg;
    host_run_activity(h);
    if (!h->retained) atomic_store(&g_live, 0);
    return NULL;
}

/* The host thread has ended, or never started. */
static void release_host(vm_host *h)
{
    pthread_mutex_destroy(&h->lock);
    pthread_cond_destroy(&h->started);
    if (!h->retained) free(h);
}

vm_host *vm_host_start(const struct vm_host_opts *opts, char *err, size_t errlen)
{
    int expected = 0;
    if (!atomic_compare_exchange_strong(&g_live, &expected, 1)) {
        snprintf(err, errlen, "a VM guest is already running or retained; restart the process");
        return NULL;
    }
    vm_host *h = calloc(1, sizeof *h);
    if (!h) {
        snprintf(err, errlen, "out of memory");
        atomic_store(&g_live, 0);
        return NULL;
    }
    h->opts = *opts;
    if (h->opts.density <= 0) h->opts.density = 1;
    h->window = (struct ANativeWindow){.width = opts->width, .height = opts->height, .format = WINDOW_FORMAT_RGBA_8888, .layer = opts->layer};
    if (!h->opts.window && opts->layer) h->opts.window = &h->window;
    atomic_init(&h->width, opts->width);
    atomic_init(&h->height, opts->height);
    atomic_init(&h->stop, 0);
    atomic_init(&h->running, 0);
    pthread_mutex_init(&h->lock, NULL);
    pthread_cond_init(&h->started, NULL);
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, HOST_STACK_BYTES);
    int rc = pthread_create(&h->thread, &attr, host_main, h);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        atomic_store(&g_live, 0);
        snprintf(err, errlen, "could not start the VM thread");
        release_host(h);
        return NULL;
    }
    pthread_mutex_lock(&h->lock);
    while (!h->start_done) pthread_cond_wait(&h->started, &h->lock);
    pthread_mutex_unlock(&h->lock);
    if (!h->start_ok) {
        snprintf(err, errlen, "%s", h->start_err);
        pthread_join(h->thread, NULL);
        release_host(h);
        return NULL;
    }
    return h;
}

int vm_host_running(vm_host *h) { return h->running; }

void vm_host_stop(vm_host *h)
{
    h->stop = 1;
    pthread_join(h->thread, NULL);
    release_host(h);
}

/* ---- input and window size ---- */

static void push_event(vm_host *h, struct host_event event)
{
    pthread_mutex_lock(&h->lock);
    int next = (h->qhead + 1) % HOST_EVENT_QUEUE;
    struct host_event *last = &h->queue[(h->qhead + HOST_EVENT_QUEUE - 1) % HOST_EVENT_QUEUE];
    if (event.kind == HOST_PAD_AXES && h->qhead != h->qtail && last->kind == HOST_PAD_AXES && last->pad == event.pad) {
        *last = event; /* only the newest position counts */
    } else if (next != h->qtail) {
        h->queue[h->qhead] = event;
        h->qhead = next;
    }
    pthread_mutex_unlock(&h->lock);
}

int host_next_event(vm_host *h, struct host_event *event)
{
    pthread_mutex_lock(&h->lock);
    int have = h->qhead != h->qtail;
    if (have) {
        *event = h->queue[h->qtail];
        h->qtail = (h->qtail + 1) % HOST_EVENT_QUEUE;
    }
    pthread_mutex_unlock(&h->lock);
    return have;
}

void vm_host_touch(vm_host *h, int phase, int id, float x, float y)
{
    push_event(h, (struct host_event){.kind = HOST_TOUCH, .phase = phase, .id = id, .x = x, .y = y});
}

void vm_host_key(vm_host *h, int key_code, int down)
{
    if (key_code > 0) push_event(h, (struct host_event){.kind = HOST_KEY, .phase = down != 0, .id = key_code});
}

void vm_host_pad_button(vm_host *h, int pad, int key_code, int down)
{
    if (key_code > 0 && pad >= 0 && pad < HENGE_PADS)
        push_event(h, (struct host_event){.kind = HOST_PAD_BUTTON, .phase = down != 0, .id = key_code, .pad = pad});
}

void vm_host_pad_axes(vm_host *h, int pad, const float *axes)
{
    struct host_event event = {.kind = HOST_PAD_AXES, .pad = pad};
    if (pad < 0 || pad >= HENGE_PADS) return;
    memcpy(event.axes, axes, sizeof event.axes);
    push_event(h, event);
}

void vm_host_resize(vm_host *h, int width, int height)
{
    atomic_store(&h->width, width);
    atomic_store(&h->height, height);
}
