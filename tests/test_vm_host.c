/* The VM host's Activity lifecycle, EGL surface, resize and touch delivery, with a fake EGL. */
#define _DARWIN_C_SOURCE
#include "henge/henge.h"
#include "henge/vm_host.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static char trace[8192];
static int swaps, window;

static void record(const char *line)
{
    pthread_mutex_lock(&lock);
    strlcat(trace, line, sizeof trace);
    strlcat(trace, "\n", sizeof trace);
    pthread_mutex_unlock(&lock);
}
static void log_line(int priority, const char *tag, const char *message, void *user)
{
    (void)priority; (void)tag; (void)user;
    record(message);
}

static void *get_display(void *native) { (void)native; return &swaps; }
static int initialize(void *d, int *major, int *minor) { (void)d; (void)major; (void)minor; return 1; }
static int choose_config(void *d, const int *attributes, void **config, int size, int *count)
{ (void)d; (void)attributes; (void)size; *config = &swaps; *count = 1; return 1; }
static void *create_surface(void *d, void *c, void *native, const int *a)
{ (void)d; (void)c; (void)a; assert(native == &window); record("eglCreateWindowSurface"); return &window; }
static void *create_context(void *d, void *c, void *share, const int *a)
{ (void)d; (void)c; (void)share; assert(a[0] == 0x3098 && a[1] == 3); record("eglCreateContext"); return &swaps; }
static int make_current(void *d, void *draw, void *read, void *context)
{ (void)d; (void)draw; (void)read; record(context ? "eglMakeCurrent" : "eglMakeCurrent none"); return 1; }
static int swap(void *d, void *s) { (void)d; (void)s; __atomic_add_fetch(&swaps, 1, __ATOMIC_RELAXED); return 1; }
static int query(void *d, void *s, int what, int *value) { (void)d; (void)s; *value = what == 0x3057 ? 320 : 240; return 1; }
static int destroy_surface(void *d, void *s) { (void)d; (void)s; record("eglDestroySurface"); return 1; }
static int destroy_context(void *d, void *c) { (void)d; (void)c; record("eglDestroyContext"); return 1; }

static const struct henge_shim_entry egl[] = {
    {"eglGetDisplay", (void *)get_display}, {"eglInitialize", (void *)initialize},
    {"eglChooseConfig", (void *)choose_config}, {"eglCreateWindowSurface", (void *)create_surface},
    {"eglCreateContext", (void *)create_context}, {"eglMakeCurrent", (void *)make_current},
    {"eglSwapBuffers", (void *)swap}, {"eglQuerySurface", (void *)query},
    {"eglDestroySurface", (void *)destroy_surface}, {"eglDestroyContext", (void *)destroy_context},
};

/* Waits up to 5 s for the host thread to log a line. */
static void wait_for(const char *line)
{
    for (int i = 0; i < 5000; i++) {
        pthread_mutex_lock(&lock);
        int found = strstr(trace, line) != NULL;
        pthread_mutex_unlock(&lock);
        if (found) return;
        nanosleep(&(struct timespec){0, 1000000}, NULL);
    }
    printf("FAIL  no \"%s\" in:\n%s", line, trace);
    assert(0);
}

static vm_host *start(const char *apk)
{
    char err[512];
    struct vm_host_opts opts = {.apk_path = apk, .window = &window, .width = 640, .height = 480, .log = log_line};
    trace[0] = 0;
    vm_host *host = vm_host_start(&opts, err, sizeof err);
    if (!host) fprintf(stderr, "%s\n", err);
    assert(host);
    wait_for("draw\n");
    return host;
}

static void expect(const char *what, const char *want)
{
    if (strcmp(trace, want) != 0) {
        printf("FAIL  %s: got\n%swant\n%s", what, trace, want);
        assert(0);
    }
    printf("PASS  %s\n", what);
}

#define CREATE "onCreate\nonStart\nonResume\neglCreateWindowSurface\neglCreateContext\neglMakeCurrent\nsurfaceCreated\n" \
               "surfaceChanged 320x240\nfocus true\n"
#define DESTROY "focus false\nonPause\nonStop\nonDestroy\neglMakeCurrent none\neglDestroySurface\neglDestroyContext\n"

int main(int argc, char **argv)
{
    assert(argc == 2);
    henge_shim_register(egl, sizeof egl / sizeof egl[0]);

    vm_host *host = start(argv[1]);
    vm_host_resize(host, 800, 600);
    wait_for("surfaceChanged 800x600\n");
    vm_host_touch(host, 1, 7, 1, 1);   /* a move without a down is ignored */
    vm_host_touch(host, 0, 7, 10, 20);
    vm_host_touch(host, 0, 7, 11, 21); /* as is a second down */
    vm_host_touch(host, 0, 8, 30, 40);
    vm_host_touch(host, 0, 9, 50, 60);
    vm_host_touch(host, 1, 8, 31, 41);
    vm_host_touch(host, 2, 7, 12, 22);
    vm_host_touch(host, 2, 9, 51, 61);
    vm_host_touch(host, 2, 8, 32, 42);
    vm_host_touch(host, 0, 1, 1, 2);
    vm_host_touch(host, 0, 2, 3, 4);
    vm_host_touch(host, 3, 2, 3, 4);
    vm_host_touch(host, 0, 5, 5, 6);
    wait_for("touch 0@0 5:5,6\n");
    vm_host_stop(host);
    assert(swaps > 0);
    /* The first resize applies the requested size, since the fake surface reported another one. */
    expect("lifecycle, surface, resize and touches",
           CREATE "surfaceChanged 640x480\nposted\ndraw\nsurfaceChanged 800x600\n"
           "touch 0@0 7:10,20\ntouch 5@1 7:10,20 8:30,40\ntouch 5@2 7:10,20 8:30,40 9:50,60\n"
           "touch 2@0 7:10,20 8:31,41 9:50,60\ntouch 6@0 7:12,22 8:31,41 9:50,60\n"
           "touch 6@1 8:31,41 9:51,61\ntouch 1@0 8:32,42\n"
           "touch 0@0 1:1,2\ntouch 5@1 1:1,2 2:3,4\ntouch 3@0 1:1,2 2:3,4\ntouch 0@0 5:5,6\n" DESTROY);

    host = start(argv[1]);
    vm_host_touch(host, 0, 99, 0, 0); /* makes the next onDrawFrame throw */
    wait_for("eglDestroyContext\n");
    vm_host_stop(host);
    expect("an exception in onDrawFrame ends the run",
           CREATE "surfaceChanged 640x480\nposted\ndraw\ntouch 0@0 99:0,0\n"
           "uncaught exception in onDrawFrame: java.lang.IllegalStateException: draw\n" DESTROY);
    puts("PASS: test_vm_host");
    return 0;
}
