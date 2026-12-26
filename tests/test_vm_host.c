/* The VM host with a fake EGL and display: Activity lifecycle, GLSurfaceView, resize, touches, EGL from Java,
 * views, canvases and controllers. */
#define _DARWIN_C_SOURCE
#include "henge/henge.h"
#include "henge/vm_host.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static char trace[16384];
static int swaps, window;
static struct { int x, y, w, h; } surface;           /* the last place_surface */
static struct { uint32_t *argb; int w, h; } plane[2]; /* what is shown */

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

static void place_surface(void *layer, int x, int y, int w, int h, void *user)
{
    (void)layer; (void)user;
    pthread_mutex_lock(&lock);
    surface.x = x; surface.y = y; surface.w = w; surface.h = h;
    pthread_mutex_unlock(&lock);
}
static void present(void *layer, int i, const uint32_t *argb, int w, int h, void *user)
{
    (void)layer; (void)user;
    size_t size = (size_t)w * (size_t)h * 4;
    pthread_mutex_lock(&lock);
    free(plane[i].argb);
    plane[i].argb = argb ? malloc(size) : NULL;
    if (argb) memcpy(plane[i].argb, argb, size);
    plane[i].w = w;
    plane[i].h = h;
    pthread_mutex_unlock(&lock);
}
/* A shown pixel, or 0 */
static uint32_t pixel(int i, int x, int y)
{
    pthread_mutex_lock(&lock);
    uint32_t color = plane[i].argb && x < plane[i].w && y < plane[i].h ? plane[i].argb[y * plane[i].w + x] : 0;
    pthread_mutex_unlock(&lock);
    return color;
}
static int count_color(int i, uint32_t color)
{
    int n = 0;
    pthread_mutex_lock(&lock);
    for (int p = 0; plane[i].argb && p < plane[i].w * plane[i].h; p++) n += plane[i].argb[p] == color;
    pthread_mutex_unlock(&lock);
    return n;
}

/* ---- EGL with two configs (alpha 8 and alpha 0) ---- */

enum { EGL_ALPHA_SIZE = 0x3021, EGL_DEPTH_SIZE = 0x3025, EGL_NONE = 0x3038, EGL_HEIGHT = 0x3056, EGL_WIDTH = 0x3057,
       EGL_CONTEXT_CLIENT_VERSION = 0x3098 };
struct context { int version; void *share; };
static char config_handles[2], pbuffer;
static int live_contexts, live_surfaces;
static _Thread_local void *current_context, *current_surface;

static int is_config(void *c) { return c == &config_handles[0] || c == &config_handles[1]; }
static void *get_display(void *native) { assert(!native); return &swaps; }
static int initialize(void *d, int *major, int *minor) { assert(d == &swaps); *major = 1; if (minor) *minor = 4; return 1; }
static int terminate(void *d) { return d == &swaps; }
static int release_thread(void) { return 1; }
static int get_error(void) { return 0x3000; }
static const char *query_string(void *d, int name) { (void)d; (void)name; return "1.4 fake"; }
static int get_configs(void *d, void **configs, int size, int *count)
{
    (void)d;
    for (int i = 0; configs && i < size && i < 2; i++) configs[i] = &config_handles[i];
    *count = configs && size < 2 ? size : 2;
    return 1;
}
static int choose_config(void *d, const int *attributes, void **configs, int size, int *count)
{
    assert(attributes);
    return get_configs(d, configs, size, count);
}
static int config_attribute(void *d, void *config, int what, int *value)
{
    (void)d;
    assert(is_config(config));
    *value = what == EGL_ALPHA_SIZE ? (config == &config_handles[0] ? 8 : 0) : what == EGL_DEPTH_SIZE ? 24 : 8;
    return 1;
}
static void *create_surface(void *d, void *c, void *native, const int *a)
{
    (void)d; (void)a;
    assert(native == &window && is_config(c));
    __atomic_add_fetch(&live_surfaces, 1, __ATOMIC_RELAXED);
    record("eglCreateWindowSurface");
    return &window;
}
static void *create_pbuffer(void *d, void *c, const int *a)
{
    (void)d;
    assert(is_config(c) && a[0] == EGL_WIDTH && a[1] == 1);
    __atomic_add_fetch(&live_surfaces, 1, __ATOMIC_RELAXED);
    return &pbuffer;
}
static void *create_context(void *d, void *c, void *share, const int *a)
{
    (void)d;
    assert(is_config(c) && a[0] == EGL_CONTEXT_CLIENT_VERSION && a[2] == EGL_NONE);
    struct context *made = malloc(sizeof *made);
    *made = (struct context){a[1], share};
    __atomic_add_fetch(&live_contexts, 1, __ATOMIC_RELAXED);
    record(share ? "eglCreateContext shared" : a[1] == 3 ? "eglCreateContext 3" : "eglCreateContext 2");
    return made;
}
static int make_current(void *d, void *draw, void *read, void *context)
{
    (void)d;
    assert(draw == read && !draw == !context);
    current_surface = draw;
    current_context = context;
    record(!context ? "eglMakeCurrent none" : draw == &pbuffer ? "eglMakeCurrent pbuffer" : "eglMakeCurrent");
    return 1;
}
static void *get_context(void) { return current_context; }
static void *get_surface(int which) { (void)which; return current_surface; }
static void *get_current_display(void) { return current_context ? &swaps : NULL; }
static int swap(void *d, void *s)
{
    (void)d;
    assert(s == &window && s == current_surface);
    __atomic_add_fetch(&swaps, 1, __ATOMIC_RELAXED);
    nanosleep(&(struct timespec){0, 2000000}, NULL);
    return 1;
}
static int query_surface(void *d, void *s, int what, int *value)
{
    (void)d;
    assert(s == &window);
    *value = what == EGL_WIDTH ? surface.w : surface.h;
    return 1;
}
static int destroy_surface(void *d, void *s)
{
    (void)d;
    __atomic_sub_fetch(&live_surfaces, 1, __ATOMIC_RELAXED);
    if (s == &window) record("eglDestroySurface");
    return 1;
}
static int destroy_context(void *d, void *c)
{
    (void)d;
    free(c);
    __atomic_sub_fetch(&live_contexts, 1, __ATOMIC_RELAXED);
    record("eglDestroyContext");
    return 1;
}

static const struct henge_shim_entry egl[] = {
    {"eglGetDisplay", (void *)get_display}, {"eglInitialize", (void *)initialize}, {"eglTerminate", (void *)terminate},
    {"eglReleaseThread", (void *)release_thread}, {"eglGetError", (void *)get_error}, {"eglQueryString", (void *)query_string},
    {"eglGetConfigs", (void *)get_configs}, {"eglChooseConfig", (void *)choose_config}, {"eglGetConfigAttrib", (void *)config_attribute},
    {"eglCreateWindowSurface", (void *)create_surface}, {"eglCreatePbufferSurface", (void *)create_pbuffer},
    {"eglCreateContext", (void *)create_context}, {"eglMakeCurrent", (void *)make_current},
    {"eglGetCurrentContext", (void *)get_context}, {"eglGetCurrentSurface", (void *)get_surface},
    {"eglGetCurrentDisplay", (void *)get_current_display},
    {"eglSwapBuffers", (void *)swap}, {"eglQuerySurface", (void *)query_surface},
    {"eglDestroySurface", (void *)destroy_surface}, {"eglDestroyContext", (void *)destroy_context},
};

/* GLES that does nothing (macOS's own OpenGL would need a context). */
static long gl_nothing(void) { return 0; }
static void *resolve_gl(const char *name) { (void)name; return (void *)gl_nothing; }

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

static vm_host *start(const char *apk, const char *wait)
{
    char err[512];
    struct vm_host_opts opts = {.apk_path = apk, .window = &window, .width = 640, .height = 480, .log = log_line,
                                .present = present, .place_surface = place_surface};
    trace[0] = 0;
    vm_host *host = vm_host_start(&opts, err, sizeof err);
    if (!host) fprintf(stderr, "%s\n%s", trace, err);
    assert(host);
    wait_for(wait);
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

static void check(const char *what, int ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) printf("%s", trace);
    assert(ok);
}

#define CREATE "onCreate\nonStart\nonResume\neglCreateContext 3\neglCreateWindowSurface\neglMakeCurrent\nsurfaceCreated\n" \
               "surfaceChanged 640x480\nfocus true\n"
#define DESTROY "focus false\nonPause\neglMakeCurrent none\neglDestroySurface\neglDestroyContext\nonStop\nonDestroy\n"

static void test_lifecycle(const char *apk)
{
    vm_host *host = start(apk, "draw\n");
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
    expect("lifecycle, surface, resize and touches",
           CREATE "posted\ndraw\nsurfaceChanged 800x600\n"
           "touch 0@0 7:10,20\ntouch 5@1 7:10,20 8:30,40\ntouch 5@2 7:10,20 8:30,40 9:50,60\n"
           "touch 2@0 7:10,20 8:31,41 9:50,60\ntouch 6@0 7:12,22 8:31,41 9:50,60\n"
           "touch 6@1 8:31,41 9:51,61\ntouch 1@0 8:32,42\n"
           "touch 0@0 1:1,2\ntouch 5@1 1:1,2 2:3,4\ntouch 3@0 1:1,2 2:3,4\ntouch 0@0 5:5,6\n" DESTROY);

    host = start(apk, "draw\n");
    vm_host_touch(host, 0, 99, 0, 0); /* makes the next onDrawFrame throw */
    wait_for("onDestroy\n");
    vm_host_stop(host);
    expect("an exception in onDrawFrame ends the run",
           CREATE "posted\ndraw\ntouch 0@0 99:0,0\n"
           "uncaught exception in onDrawFrame: java.lang.IllegalStateException: draw\n" DESTROY);
    check("a full-screen GLSurfaceView has no planes above it", !plane[0].argb && !plane[1].argb);
}

static void test_egl(const char *apk)
{
    henge_pad_connect(0, "Test Pad");
    vm_host *host = start(apk, "drawing\n");
    check("onCreate finds a connected controller", strstr(trace, "controller 1: Test Pad\n") != NULL);
    check("Java shares contexts", strstr(trace, "eglCreateContext shared\neglMakeCurrent pbuffer\n") != NULL);
    float axes[HENGE_PAD_AXES] = {[HENGE_PAD_LX] = -0.5f, [HENGE_PAD_LY] = -0.25f, [HENGE_PAD_RX] = 0.5f, [HENGE_PAD_RY] = 1, [HENGE_PAD_LT] = 0.75f,
                                  [HENGE_PAD_RT] = 0.125f, [HENGE_PAD_HAT_X] = 0, [HENGE_PAD_HAT_Y] = -1};
    vm_host_pad_axes(host, 0, axes);
    wait_for("stick 1 -0.5,0.25 right 0.5,1.0 triggers 0.75,0.125 hat 0.0,-1.0\n");
    axes[HENGE_PAD_LX] = 1;
    vm_host_pad_axes(host, 0, axes); /* unhandled: arrow keys, the hat before the stick */
    wait_for("down KEYCODE_DPAD_RIGHT device 1\n");
    wait_for("down KEYCODE_DPAD_UP device 1\n");
    axes[HENGE_PAD_LX] = 0;
    vm_host_pad_axes(host, 0, axes);
    wait_for("up KEYCODE_DPAD_RIGHT\n");
    wait_for("up KEYCODE_DPAD_UP\n");
    vm_host_pad_button(host, 0, 99, 1); /* X is handled */
    vm_host_pad_button(host, 0, 99, 0);
    vm_host_pad_button(host, 0, 96, 1); /* A is not */
    vm_host_pad_button(host, 0, 96, 0);
    wait_for("up KEYCODE_BUTTON_A\nup KEYCODE_DPAD_CENTER\n");
    check("controller buttons", strstr(trace, "down KEYCODE_BUTTON_X device 1 button\nup KEYCODE_BUTTON_X\n"
                                              "down KEYCODE_BUTTON_A device 1 button\ndown KEYCODE_DPAD_CENTER device 1\n") != NULL);
    vm_host_pad_button(host, 0, 97, 1); /* B is Back, which finishes the activity */
    vm_host_pad_button(host, 0, 97, 0);
    wait_for("render thread ended\n");
    vm_host_stop(host);
    henge_pad_connect(0, NULL);
    check("Java EGL14 and EGL10", !strstr(trace, "FAIL") && !strstr(trace, "exception"));
    check("every context and surface was destroyed", !live_contexts && !live_surfaces);
}

static void test_views(const char *apk)
{
    vm_host *host = start(apk, "button ");
    int x, y;
    assert(sscanf(strstr(trace, "button "), "button %d,%d", &x, &y) == 2);
    for (int i = 0; i < 2000 && !(count_color(0, 0xff263238) && count_color(1, 0xffe8eef7)); i++) nanosleep(&(struct timespec){0, 1000000}, NULL);
    check("the window's background", pixel(1, 1, 1) == 0xffe8eef7);
    check("text", count_color(1, 0xff1a237e) > 50);
    check("a view that paints itself", count_color(1, 0xff3f51b5) > 100 && count_color(1, 0xff009688) > 100);
    check("the SurfaceView is placed below the views", surface.x == 16 && surface.y > 200 && surface.w == 608 && surface.h > 20);
    check("the window is see-through there", pixel(1, surface.x + 5, surface.y + 5) == 0 && pixel(1, surface.x + 5, surface.y - 3) != 0);
    check("a thread draws it with lockCanvas", plane[0].w == surface.w && plane[0].h == surface.h && count_color(0, 0xffffc107) > 10);
    int before = count_color(1, 0xff009688); /* the progress bar */
    vm_host_touch(host, 0, 1, (float)x, (float)y);
    vm_host_touch(host, 2, 1, (float)x, (float)y);
    wait_for("clicked 1\n");
    for (int i = 0; i < 2000 && count_color(1, 0xff009688) == before; i++) nanosleep(&(struct timespec){0, 1000000}, NULL);
    check("a click repaints", count_color(1, 0xff009688) > before);
    vm_host_resize(host, 480, 800);
    wait_for("surface 448x");
    vm_host_stop(host);
    check("resize and stop", strstr(trace, "bouncer ended\n") && !strstr(trace, "exception") && !plane[0].argb);
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    setvbuf(stdout, NULL, _IOLBF, 0);
    henge_gl_set_backend(resolve_gl);
    henge_shim_register(egl, sizeof egl / sizeof egl[0]);
    test_lifecycle(argv[1]);
    test_egl(argv[2]);
    test_views(argv[3]);
    puts("PASS: test_vm_host");
    return 0;
}
