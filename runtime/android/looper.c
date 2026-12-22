/* ALooper: poll(2) over the registered fds plus a wake pipe. */
#define _DARWIN_C_SOURCE
#include "../android.h"
#include "../shim.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static _Thread_local struct ALooper *t_looper;

void hr_set_nonblock(int fd)
{
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

static struct ALooper *shim_looper_prepare(int opts)
{
    (void)opts;
    if (t_looper)
        return t_looper;
    struct ALooper *l = calloc(1, sizeof *l);
    if (!l)
        return NULL;
    if (pipe(l->wake) != 0) {
        free(l);
        return NULL;
    }
    hr_set_nonblock(l->wake[0]);
    hr_set_nonblock(l->wake[1]);
    l->refs = 1;
    pthread_mutex_init(&l->lock, NULL);
    t_looper = l;
    return l;
}

static struct ALooper *shim_looper_for_thread(void)
{
    return t_looper;
}

static void shim_looper_acquire(struct ALooper *l)
{
    __atomic_add_fetch(&l->refs, 1, __ATOMIC_RELAXED);
}

static void shim_looper_release(struct ALooper *l)
{
    if (__atomic_sub_fetch(&l->refs, 1, __ATOMIC_ACQ_REL) != 0)
        return;
    if (t_looper == l)
        t_looper = NULL;
    close(l->wake[0]);
    close(l->wake[1]);
    pthread_mutex_destroy(&l->lock);
    free(l->fds);
    free(l->pending);
    free(l);
}

static void shim_looper_wake(struct ALooper *l)
{
    char b = 1;
    (void)!write(l->wake[1], &b, 1); /* a full pipe already means "wake pending" */
}

int hr_looper_add_fd(struct ALooper *l, int fd, int ident, int events, hr_looper_cb cb, void *data)
{
    if (!l || fd < 0 || (!cb && ident < 0))
        return -1;
    pthread_mutex_lock(&l->lock);
    struct hr_looper_fd *slot = NULL;
    for (size_t i = 0; i < l->nfds; i++)
        if (l->fds[i].fd == fd)
            slot = &l->fds[i];
    if (!slot) {
        struct hr_looper_fd *n = realloc(l->fds, (l->nfds + 1) * sizeof *n);
        if (!n) {
            pthread_mutex_unlock(&l->lock);
            return -1;
        }
        l->fds = n;
        slot = &l->fds[l->nfds++];
    }
    *slot = (struct hr_looper_fd){fd, cb ? -2 : ident, events, cb, data};
    pthread_mutex_unlock(&l->lock);
    if (t_looper != l)
        shim_looper_wake(l); /* another thread may be blocked in poll with the old set */
    return 1;
}

int hr_looper_remove_fd(struct ALooper *l, int fd)
{
    int found = 0;
    if (!l)
        return -1;
    pthread_mutex_lock(&l->lock);
    for (size_t i = 0; i < l->nfds; i++) {
        if (l->fds[i].fd == fd) {
            memmove(&l->fds[i], &l->fds[i + 1], (l->nfds - i - 1) * sizeof *l->fds);
            l->nfds--;
            found = 1;
            break;
        }
    }
    pthread_mutex_unlock(&l->lock);
    return found;
}

static short poll_events(int events)
{
    return (short)(((events & AL_EVENT_INPUT) ? POLLIN : 0) | ((events & AL_EVENT_OUTPUT) ? POLLOUT : 0));
}

static int looper_events(short revents)
{
    return ((revents & POLLIN) ? AL_EVENT_INPUT : 0) | ((revents & POLLOUT) ? AL_EVENT_OUTPUT : 0) |
           ((revents & (POLLERR | POLLNVAL)) ? AL_EVENT_ERROR : 0) | ((revents & POLLHUP) ? AL_EVENT_HANGUP : 0);
}

static int deliver(const struct hr_looper_ready *r, int *out_fd, int *out_events, void **out_data)
{
    if (out_fd) *out_fd = r->fd;
    if (out_events) *out_events = r->events;
    if (out_data) *out_data = r->data;
    return r->ident;
}

static int shim_looper_poll_once(int timeout_ms, int *out_fd, int *out_events, void **out_data)
{
    struct ALooper *l = t_looper;
    if (!l)
        return AL_POLL_ERROR;
    if (out_fd) *out_fd = 0;
    if (out_events) *out_events = 0;
    if (out_data) *out_data = NULL;

    if (l->pending_pos < l->npending)
        return deliver(&l->pending[l->pending_pos++], out_fd, out_events, out_data);
    l->npending = l->pending_pos = 0;

    pthread_mutex_lock(&l->lock);
    size_t n = l->nfds;
    struct hr_looper_fd *snap = malloc((n ? n : 1) * sizeof *snap);
    struct pollfd *pfds = malloc((n + 1) * sizeof *pfds);
    if (!snap || !pfds) {
        pthread_mutex_unlock(&l->lock);
        free(snap);
        free(pfds);
        return AL_POLL_ERROR;
    }
    memcpy(snap, l->fds, n * sizeof *snap);
    pthread_mutex_unlock(&l->lock);

    pfds[0] = (struct pollfd){l->wake[0], POLLIN, 0};
    for (size_t i = 0; i < n; i++)
        pfds[i + 1] = (struct pollfd){snap[i].fd, poll_events(snap[i].events), 0};

    int rc = poll(pfds, (nfds_t)(n + 1), timeout_ms < 0 ? -1 : timeout_ms);
    int result = rc < 0 ? (errno == EINTR ? AL_POLL_WAKE : AL_POLL_ERROR) : rc == 0 ? AL_POLL_TIMEOUT : AL_POLL_WAKE;

    if (rc > 0) {
        if (pfds[0].revents & POLLIN) {
            char drain[64];
            while (read(l->wake[0], drain, sizeof drain) > 0) {}
        }
        for (size_t i = 0; i < n; i++) {
            int ev = looper_events(pfds[i + 1].revents);
            if (!ev)
                continue;
            if (snap[i].cb) {
                if (!snap[i].cb(snap[i].fd, ev, snap[i].data))
                    hr_looper_remove_fd(l, snap[i].fd);
                result = AL_POLL_CALLBACK;
            } else {
                struct hr_looper_ready *p = realloc(l->pending, (l->npending + 1) * sizeof *p);
                if (!p)
                    continue;
                l->pending = p;
                l->pending[l->npending++] = (struct hr_looper_ready){snap[i].fd, snap[i].ident, ev, snap[i].data};
            }
        }
        if (l->pending_pos < l->npending)
            result = deliver(&l->pending[l->pending_pos++], out_fd, out_events, out_data);
    }
    free(snap);
    free(pfds);
    return result;
}

static int shim_looper_poll_all(int timeout_ms, int *out_fd, int *out_events, void **out_data)
{
    int r;
    while ((r = shim_looper_poll_once(timeout_ms, out_fd, out_events, out_data)) == AL_POLL_CALLBACK) {}
    return r;
}

#define E HR_SHIM
const struct hr_shim_entry hr_shim_looper[] = {
    E("ALooper_prepare", shim_looper_prepare),
    E("ALooper_forThread", shim_looper_for_thread),
    E("ALooper_acquire", shim_looper_acquire),
    E("ALooper_release", shim_looper_release),
    E("ALooper_wake", shim_looper_wake),
    E("ALooper_addFd", hr_looper_add_fd),
    E("ALooper_removeFd", hr_looper_remove_fd),
    E("ALooper_pollOnce", shim_looper_poll_once),
    E("ALooper_pollAll", shim_looper_poll_all),
};
#undef E
const size_t hr_shim_looper_count = sizeof hr_shim_looper / sizeof hr_shim_looper[0];
