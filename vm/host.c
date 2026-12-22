/* The host: runs an APK's launcher Activity on henge-vm. One thread does everything an Android app
 * has several threads for (UI, GL, handlers): it creates the activity, owns the EGL surface and loops
 * { touches and keys, Handler callbacks, onDrawFrame, swap }. */
#include "host_egl.h"
#include "vm.h"
#include "henge/apk.h"
#include "henge/henge.h"
#include "henge/jni.h"
#include "../runtime/android.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define EVENT_QUEUE 256

/* A touch (phase: enum henge_touch_phase) or a key (phase: 1 = down, id: key code). */
struct event { int is_key, phase, id; float x, y; };

struct vm_host {
    struct vm_host_opts opts;
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t started;
    int start_done, start_ok;
    char start_err[256];
    atomic_int stop;
    atomic_int running;
    struct event queue[EVENT_QUEUE];
    int qhead, qtail;
    struct ANativeWindow window;
    atomic_int width, height;
    int retained; /* native libraries can keep JavaVM/window pointers until process exit */
};

static atomic_int g_live;
static vm_host *g_host; /* the log / asset callbacks have no user pointer */

static void log_line(vm_host *h, int prio, const char *tag, const char *msg)
{
    if (h->opts.log) h->opts.log(prio, tag, msg, h->opts.user);
    else fprintf(stderr, "[%s] %s\n", tag, msg);
}

static void android_log(int prio, const char *tag, const char *msg)
{
    if (g_host) log_line(g_host, prio, tag, msg);
}

/* ---- assets from the APK ---- */

static henge_apk *g_apk;

static void asset_reader(const char *name, uint8_t **data, size_t *size)
{
    char path[512];
    char err[128];
    snprintf(path, sizeof path, "assets/%s", name);
    long i = g_apk ? henge_apk_find(g_apk, path) : -1;
    if (i >= 0) henge_apk_extract(g_apk, (size_t)i, data, size, err, sizeof err);
}

/* ANativeWindow_fromSurface. env and surface come from native code, so this goes through JNI. */
static struct ANativeWindow *window_from_surface(void *jni, void *surface)
{
    JNIEnv *env = jni;
    jclass cls = (*env)->GetObjectClass(env, surface);
    jfieldID valid = cls ? (*env)->GetFieldID(env, cls, "valid", "Z") : NULL;
    int usable = valid && (*env)->GetBooleanField(env, surface, valid);
    (*env)->DeleteLocalRef(env, cls);
    return !usable ? NULL : g_host->opts.window ? g_host->opts.window : &g_host->window;
}

/* ---- calling into the VM ---- */

static void report_exception(vm_host *h, Thread *t, const char *what)
{
    Object *e = vm_obj(t->vm, t->exception);
    char msg[600] = "";
    if (e) {
        Method *ts = vm_lookup_virtual(e->cls, t->vm->sig_to_string);
        Ref saved = t->exception;
        t->exception = 0;
        if (ts) {
            Ref s = (Ref)vm_invoke(t, ts, (uint32_t[]){saved});
            if (!t->exception && s) {
                char *u = vm_string_utf8(t->vm, s);
                snprintf(msg, sizeof msg, "%s", u);
                free(u);
            }
        }
        if (!msg[0]) snprintf(msg, sizeof msg, "%s", e->cls->name);
    }
    t->exception = 0;
    char line[800];
    snprintf(line, sizeof line, "uncaught exception in %s: %s", what, msg);
    log_line(h, 6, "henge-vm", line);
}

/* The implementation of name+proto that a virtual call on an instance of cls reaches, or NULL. */
static Method *find_virtual(Class *cls, const char *name, const char *proto)
{
    Method *m = vm_find_method(cls, name, proto);
    Method *v = m ? vm_lookup_virtual(cls, m->sig) : NULL;
    return v ? v : m;
}

/* Calls an instance method by name; returns 0 and reports on failure. */
static int call(vm_host *h, Thread *t, Ref self, const char *name, const char *proto, uint32_t *extra, int nextra)
{
    Object *o = vm_obj(t->vm, self);
    char sig[300];
    snprintf(sig, sizeof sig, "%s%s", name, proto);
    Method *m = find_virtual(o->cls, name, proto);
    if (!m) {
        char line[400];
        snprintf(line, sizeof line, "%s has no method %s", o->cls->name, sig);
        log_line(h, 6, "henge-vm", line);
        return 0;
    }
    uint32_t args[8] = {self};
    for (int i = 0; i < nextra && i < 7; i++) args[1 + i] = extra[i];
    vm_invoke(t, m, args);
    if (t->exception) {
        report_exception(h, t, name);
        return 0;
    }
    return 1;
}

/* ---- the thread ---- */

static void start_result(vm_host *h, int ok, const char *err)
{
    pthread_mutex_lock(&h->lock);
    h->start_ok = ok;
    if (err) snprintf(h->start_err, sizeof h->start_err, "%s", err);
    h->start_done = 1;
    pthread_cond_broadcast(&h->started);
    pthread_mutex_unlock(&h->lock);
}

static uint8_t *read_apk_entry(henge_apk *apk, const char *name, size_t *size)
{
    long i = henge_apk_find(apk, name);
    if (i < 0) return NULL;
    uint8_t *data;
    char err[128];
    return henge_apk_extract(apk, (size_t)i, &data, size, err, sizeof err) == 0 ? data : NULL;
}

#define MAX_DEX 31
#define MAX_FINGERS 10

/* android.view.MotionEvent actions; pointer actions carry the finger's index in bits 8-15. */
enum { ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2, ACTION_CANCEL = 3, ACTION_POINTER_DOWN = 5, ACTION_POINTER_UP = 6 };

/* One run of an Activity: everything host_main's steps share. Only the host thread touches it. */
struct run {
    vm_host *h;
    VM *vm;
    Thread *t;
    uint8_t *dex_data[MAX_DEX];
    size_t ndex;
    struct egl egl;
    int have_gl, width, height, meta_state;
    Class *activity_cls;
    Ref activity, view, motion; /* pinned; view is the SurfaceView, or 0 */

    /* Members resolved once: the loop runs every frame (~250/s) and on every touch. */
    uint32_t off_finished, off_action, off_count, off_ids, off_xs, off_ys;
    Method *run_pending, *draw_frame, *dispatch_touch;

    struct { int id; float x, y; } fingers[MAX_FINGERS];
    int nfingers;
};

/* Every setup step returns 0, or reports why the start failed and returns -1. */
static int fail_start(struct run *r, const char *why)
{
    start_result(r->h, 0, why);
    return -1;
}

static int fail_exception(struct run *r, const char *what, const char *why)
{
    report_exception(r->h, r->t, what);
    return fail_start(r, why);
}

static int call_activity(struct run *r, const char *name, const char *proto, uint32_t *extra, int nextra)
{
    return call(r->h, r->t, r->activity, name, proto, extra, nextra);
}

/* A pinned instance of one of henge's own classes, built with its no-argument constructor. */
static Ref new_pinned(struct run *r, Class *cls)
{
    Ref object = vm_new_object(r->t, cls);
    vm_pin(r->vm, object);
    vm_invoke(r->t, vm_find_method(cls, "<init>", "()V"), (uint32_t[]){object});
    return object;
}

/* Opens the APK, creates the VM (entered on return) and adds classes.dex, classes2.dex, ... */
static int load_apk(struct run *r, struct henge_apk_manifest *manifest)
{
    char err[512];
    g_apk = henge_apk_open(r->h->opts.apk_path, err, sizeof err);
    if (!g_apk || henge_apk_read_manifest(g_apk, manifest, err, sizeof err) != 0)
        return fail_start(r, err);
    if (!manifest->launcher_activity[0])
        return fail_start(r, "the manifest has no MAIN / LAUNCHER activity");

    r->vm = vm_create();
    if (!r->vm)
        return fail_start(r, "could not create the VM");
    r->t = vm_main_thread(r->vm);
    vm_enter(r->t);
    while (r->ndex < MAX_DEX) {
        char name[32] = "classes.dex";
        if (r->ndex) snprintf(name, sizeof name, "classes%zu.dex", r->ndex + 1);
        size_t size;
        uint8_t *data = read_apk_entry(g_apk, name, &size);
        if (!data) break;
        r->dex_data[r->ndex++] = data;
        if (vm_add_dex(r->vm, data, size, err, sizeof err) != 0)
            return fail_start(r, err);
    }
    return r->ndex ? 0 : fail_start(r, "the APK has no classes.dex");
}

/* Constructs the launcher Activity and takes it through onCreate, onStart and onResume. */
static int create_activity(struct run *r, const char *name)
{
    char desc[300];
    snprintf(desc, sizeof desc, "L%s;", name);
    for (char *p = desc; *p; p++) if (*p == '.') *p = '/';
    Class *cls = r->activity_cls = vm_find_class(r->vm, desc);
    if (!cls || !vm_instance_of(cls, vm_find_class(r->vm, "Landroid/app/Activity;"))) {
        char err[512];
        snprintf(err, sizeof err, "%s is not an android.app.Activity", name);
        return fail_start(r, err);
    }
    if (vm_init_class(r->t, cls) != 0)
        return fail_exception(r, "class init", "activity class initialization failed");
    r->activity = vm_new_object(r->t, cls);
    vm_pin(r->vm, r->activity);
    Method *ctor = vm_find_method(cls, "<init>", "()V");
    if (!ctor)
        return fail_start(r, "the activity has no no-argument constructor");
    vm_invoke(r->t, ctor, (uint32_t[]){r->activity});
    if (r->t->exception)
        return fail_exception(r, "constructor", "activity constructor threw");

    Ref bundle = new_pinned(r, vm_find_class(r->vm, "Landroid/os/Bundle;"));
    if (!call_activity(r, "henge_create", "(Landroid/os/Bundle;)V", (uint32_t[]){bundle}, 1))
        return fail_start(r, "onCreate threw");
    call_activity(r, "henge_start", "()V", NULL, 0);
    call_activity(r, "henge_resume", "()V", NULL, 0);
    return 0;
}

static void surface_changed(struct run *r)
{
    uint32_t size[2] = {(uint32_t)r->width, (uint32_t)r->height};
    call_activity(r, "henge_layout", "(II)V", size, 2);
    if (r->view) call(r->h, r->t, r->view, "henge_surfaceChanged", "(II)V", size, 2);
}

/* Finds the SurfaceView in the content view and gives it its surface. A GLSurfaceView gets an EGL
 * context on this thread; the app draws into any other SurfaceView itself (ANativeWindow_fromSurface). */
static int attach_view(struct run *r)
{
    VM *vm = r->vm;
    r->width = r->h->opts.width;
    r->height = r->h->opts.height;
    r->view = (Ref)vm_invoke(r->t, vm_find_method(r->activity_cls, "henge_surfaceView", "()Landroid/view/SurfaceView;"), (uint32_t[]){r->activity});
    if (r->t->exception)
        return fail_exception(r, "content view", "the content view threw");
    if (r->view) {
        vm_pin(vm, r->view);
        Object *view = vm_obj(vm, r->view);
        Class *gl = vm_find_class(vm, "Landroid/opengl/GLSurfaceView;");
        if (vm_instance_of(view->cls, gl)) {
            int version = (int)view->u.words[vm_field_offset(gl, "henge_glVersion")];
            if (egl_setup(&r->egl, r->h->opts.window, version, &r->width, &r->height) != 0)
                return fail_start(r, "could not create the EGL surface");
            r->have_gl = 1;
        }
        call_activity(r, "henge_layout", "(II)V", (uint32_t[]){(uint32_t)r->width, (uint32_t)r->height}, 2);
        call(r->h, r->t, r->view, "henge_surfaceCreated", "()V", NULL, 0);
    } else {
        log_line(r->h, 5, "henge-vm", "the content view has no SurfaceView: nothing to draw");
    }
    surface_changed(r);
    call_activity(r, "henge_focus", "(Z)V", (uint32_t[]){1}, 1);
    return 0;
}

/* Creates the MotionEvent reused for every touch and resolves what the loop calls. */
static int prepare_loop(struct run *r)
{
    VM *vm = r->vm;
    Class *motion = vm_find_class(vm, "Landroid/view/MotionEvent;"), *handler = vm_find_class(vm, "Landroid/os/Handler;");
    r->motion = new_pinned(r, motion);
    r->off_finished = vm_field_offset(r->activity_cls, "henge_finished");
    r->off_action = vm_field_offset(motion, "action");
    r->off_count = vm_field_offset(motion, "count");
    r->off_ids = vm_field_offset(motion, "ids");
    r->off_xs = vm_field_offset(motion, "xs");
    r->off_ys = vm_field_offset(motion, "ys");
    r->run_pending = handler ? vm_find_method(handler, "runPending", "()V") : NULL;
    Class *view = r->view ? vm_obj(vm, r->view)->cls : NULL;
    r->draw_frame = r->have_gl ? find_virtual(view, "henge_drawFrame", "()Z") : NULL;
    r->dispatch_touch = find_virtual(r->activity_cls, "dispatchTouchEvent", "(Landroid/view/MotionEvent;)Z");
    if (r->off_finished == UINT32_MAX || r->off_action == UINT32_MAX || r->off_count == UINT32_MAX ||
        r->off_ids == UINT32_MAX || r->off_xs == UINT32_MAX || r->off_ys == UINT32_MAX || !r->run_pending ||
        (r->have_gl && !r->draw_frame) || !r->dispatch_touch)
        return fail_start(r, "henge's android classes lack a member the host needs");
    if (vm_init_class(r->t, handler) != 0)
        return fail_exception(r, "Handler", "Handler.<clinit> threw");
    return 0;
}

static void apply_resize(struct run *r)
{
    int width = atomic_load(&r->h->width), height = atomic_load(&r->h->height);
    if (width <= 0 || height <= 0 || (width == r->width && height == r->height))
        return;
    r->width = r->h->window.width = width;
    r->height = r->h->window.height = height;
    surface_changed(r);
}

static int next_event(vm_host *h, struct event *event)
{
    pthread_mutex_lock(&h->lock);
    int have = h->qhead != h->qtail;
    if (have) {
        *event = h->queue[h->qtail];
        h->qtail = (h->qtail + 1) % EVENT_QUEUE;
    }
    pthread_mutex_unlock(&h->lock);
    return have;
}

/* Updates the fingers that are down and returns the MotionEvent action, or -1 to ignore the touch. */
static int track_finger(struct run *r, const struct event *touch, int *index)
{
    int i = r->nfingers - 1, action;
    while (i >= 0 && r->fingers[i].id != touch->id) i--;
    if (touch->phase == HENGE_TOUCH_BEGAN) {
        if (i >= 0 || r->nfingers == MAX_FINGERS) return -1;
        i = r->nfingers++;
        r->fingers[i].id = touch->id;
        action = i == 0 ? ACTION_DOWN : (ACTION_POINTER_DOWN | i << 8);
    } else if (i < 0) {
        return -1;
    } else if (touch->phase == HENGE_TOUCH_MOVED) {
        action = ACTION_MOVE;
    } else if (touch->phase == HENGE_TOUCH_ENDED) {
        action = r->nfingers == 1 ? ACTION_UP : (ACTION_POINTER_UP | i << 8);
    } else {
        action = ACTION_CANCEL;
    }
    r->fingers[i].x = touch->x;
    r->fingers[i].y = touch->y;
    *index = i;
    return action;
}

static void dispatch_touch(struct run *r, int action)
{
    VM *vm = r->vm;
    Object *e = vm_obj(vm, r->motion);
    e->u.words[r->off_action] = (uint32_t)action;
    e->u.words[r->off_count] = (uint32_t)r->nfingers;
    int32_t *ids = (int32_t *)vm_obj(vm, e->u.words[r->off_ids])->u.bytes;
    float *xs = (float *)vm_obj(vm, e->u.words[r->off_xs])->u.bytes;
    float *ys = (float *)vm_obj(vm, e->u.words[r->off_ys])->u.bytes;
    for (int i = 0; i < r->nfingers; i++) {
        ids[i] = r->fingers[i].id;
        xs[i] = r->fingers[i].x;
        ys[i] = r->fingers[i].y;
    }
    vm_invoke(r->t, r->dispatch_touch, (uint32_t[]){r->activity, r->motion});
    if (r->t->exception) report_exception(r->h, r->t, "dispatchTouchEvent");
}

static void dispatch_key(struct run *r, int key_code, int down)
{
    r->meta_state = hr_key_meta(r->meta_state, key_code, down);
    call_activity(r, "henge_key", "(III)V", (uint32_t[]){!down, (uint32_t)key_code, (uint32_t)r->meta_state}, 3);
}

static void pump_events(struct run *r)
{
    struct event touch;
    while (next_event(r->h, &touch)) {
        if (touch.is_key) { dispatch_key(r, touch.id, touch.phase); continue; }
        int i, action = track_finger(r, &touch, &i);
        if (action < 0) continue;
        dispatch_touch(r, action);
        /* A lifted finger is still part of its own event, so it is dropped afterwards. */
        if (touch.phase == HENGE_TOUCH_ENDED) {
            memmove(&r->fingers[i], &r->fingers[i + 1], (size_t)(r->nfingers - i - 1) * sizeof r->fingers[0]);
            r->nfingers--;
        } else if (touch.phase == HENGE_TOUCH_CANCELLED) {
            r->nfingers = 0;
        }
    }
}

/* One turn of the loop, with the VM entered. Returns 0 when the activity is done or threw. */
static int run_frame(struct run *r)
{
    apply_resize(r);
    pump_events(r);
    vm_invoke(r->t, r->run_pending, NULL);
    if (r->t->exception) { report_exception(r->h, r->t, "Handler"); return 0; }
    if (r->have_gl) {
        Ref drawn = (Ref)vm_invoke(r->t, r->draw_frame, (uint32_t[]){r->view});
        if (r->t->exception) { report_exception(r->h, r->t, "onDrawFrame"); return 0; }
        if (drawn & 0xff) { /* may wait for the display */
            unsigned depth = vm_suspend(r->t);
            egl_swap(&r->egl);
            vm_resume(r->t, depth);
        }
    }
    return !(vm_obj(r->vm, r->activity)->u.words[r->off_finished] & 0xff);
}

static void run_loop(struct run *r)
{
    while (!r->h->stop) {
        vm_enter(r->t);
        int more = run_frame(r);
        vm_leave(r->t);
        if (!more) break;
        usleep(4000);
    }
}

static void destroy_activity(struct run *r)
{
    call_activity(r, "henge_focus", "(Z)V", (uint32_t[]){0}, 1);
    call_activity(r, "henge_pause", "()V", NULL, 0);
    if (r->view) call(r->h, r->t, r->view, "henge_surfaceDestroyed", "()V", NULL, 0);
    call_activity(r, "henge_stop", "()V", NULL, 0);
    call_activity(r, "henge_destroy", "()V", NULL, 0);
}

/* Releases whatever the run got as far as creating. */
static void teardown(struct run *r)
{
    vm_host *h = r->h;
    egl_teardown(&r->egl);
    h->running = 0;
    if (r->t) while (r->t->lock_depth) vm_leave(r->t);
    int running = r->vm ? vm_stop_java_threads(r->t, 2000) : 0;
    if (r->vm && (running || vm_jni_has_libraries(r->vm))) {
        /* Stop the frame loop, retaining everything a native worker could still reference.
         * There is no safe way to cancel arbitrary guest pthreads or unload their code. */
        vm_enter(r->t);
        r->t->jni_detached = 1;
        vm_leave(r->t);
        h->retained = 1;
        return;
    }
    vm_android_log = NULL;
    vm_asset_reader = NULL;
    hr_window_from_surface = NULL;
    henge_apk_close(g_apk);
    g_apk = NULL;
    vm_destroy(r->vm);
    for (size_t i = 0; i < r->ndex; i++)
        free(r->dex_data[i]);
    g_host = NULL;
    atomic_store(&g_live, 0);
}

static void *host_main(void *arg)
{
    struct run r = {.h = arg};
    struct henge_apk_manifest manifest;
    g_host = r.h;
    vm_android_log = android_log;
    vm_asset_reader = asset_reader;
    hr_window_from_surface = window_from_surface;
    if (load_apk(&r, &manifest) == 0 && create_activity(&r, manifest.launcher_activity) == 0 &&
        attach_view(&r) == 0 && prepare_loop(&r) == 0) {
        r.h->running = 1;
        vm_leave(r.t);
        start_result(r.h, 1, NULL);
        run_loop(&r);
        vm_enter(r.t);
        destroy_activity(&r);
    }
    teardown(&r);
    return NULL;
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
    h->window = (struct ANativeWindow){.width = opts->width, .height = opts->height, .format = 1, .layer = opts->layer};
    if (!h->opts.window && opts->layer) h->opts.window = &h->window;
    atomic_init(&h->width, opts->width);
    atomic_init(&h->height, opts->height);
    atomic_init(&h->stop, 0);
    atomic_init(&h->running, 0);
    pthread_mutex_init(&h->lock, NULL);
    pthread_cond_init(&h->started, NULL);
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 16u << 20);
    int rc = pthread_create(&h->thread, &attr, host_main, h);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        atomic_store(&g_live, 0);
        snprintf(err, errlen, "could not start the VM thread");
        pthread_mutex_destroy(&h->lock);
        pthread_cond_destroy(&h->started);
        if (!h->retained) free(h);
        return NULL;
    }
    pthread_mutex_lock(&h->lock);
    while (!h->start_done) pthread_cond_wait(&h->started, &h->lock);
    pthread_mutex_unlock(&h->lock);
    if (!h->start_ok) {
        snprintf(err, errlen, "%s", h->start_err);
        pthread_join(h->thread, NULL);
        pthread_mutex_destroy(&h->lock);
        pthread_cond_destroy(&h->started);
        if (!h->retained) free(h);
        return NULL;
    }
    return h;
}

static void push_event(vm_host *h, struct event event)
{
    pthread_mutex_lock(&h->lock);
    int next = (h->qhead + 1) % EVENT_QUEUE;
    if (next != h->qtail) {
        h->queue[h->qhead] = event;
        h->qhead = next;
    }
    pthread_mutex_unlock(&h->lock);
}

void vm_host_touch(vm_host *h, int phase, int id, float x, float y)
{
    push_event(h, (struct event){.phase = phase, .id = id, .x = x, .y = y});
}

void vm_host_key(vm_host *h, int key_code, int down)
{
    if (key_code > 0) push_event(h, (struct event){.is_key = 1, .phase = down != 0, .id = key_code});
}

int vm_host_running(vm_host *h) { return h->running; }

void vm_host_resize(vm_host *h, int width, int height)
{
    atomic_store(&h->width, width);
    atomic_store(&h->height, height);
}

void vm_host_stop(vm_host *h)
{
    h->stop = 1;
    pthread_join(h->thread, NULL);
    pthread_mutex_destroy(&h->lock);
    pthread_cond_destroy(&h->started);
    if (!h->retained) free(h);
}
