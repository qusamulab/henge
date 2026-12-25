/* The host thread: runs an APK's launcher Activity on henge-vm. One thread does everything an Android
 * app has several threads for (UI, GL, handlers): it creates the activity, owns the EGL surface and
 * loops { touches and keys, Handler callbacks, onDrawFrame, swap }. */
#include "host_egl.h"
#include "host_internal.h"
#include "henge/apk.h"
#include "henge/jni.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_DEX 31
#define FRAME_INTERVAL_US 4000
#define STOP_TIMEOUT_MS 2000

/* ---- services the VM and the runtime call back into; they have no user pointer ---- */

static vm_host *g_host;
static henge_apk *g_apk;

static void android_log(int prio, const char *tag, const char *msg)
{
    if (g_host) host_log(g_host, prio, tag, msg);
}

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
    host_log(h, VM_LOG_ERROR, "henge-vm", line);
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
    Method *m = find_virtual(o->cls, name, proto);
    if (!m) {
        char line[400];
        snprintf(line, sizeof line, "%s has no method %s%s", o->cls->name, name, proto);
        host_log(h, VM_LOG_ERROR, "henge-vm", line);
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

/* ---- setup ---- */

static uint8_t *read_apk_entry(henge_apk *apk, const char *name, size_t *size)
{
    long i = henge_apk_find(apk, name);
    if (i < 0) return NULL;
    uint8_t *data;
    char err[128];
    return henge_apk_extract(apk, (size_t)i, &data, size, err, sizeof err) == 0 ? data : NULL;
}

/* One run of an Activity: everything the steps below share. Only the host thread touches it. */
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
    int missing_member;

    struct hr_touches touches;
};

/* Every setup step returns 0, or reports why the start failed and returns -1. */
static int fail_start(struct run *r, const char *why)
{
    host_start_result(r->h, 0, why);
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
        host_log(r->h, VM_LOG_WARN, "henge-vm", "the content view has no SurfaceView: nothing to draw");
    }
    surface_changed(r);
    call_activity(r, "henge_focus", "(Z)V", (uint32_t[]){1}, 1);
    return 0;
}

static uint32_t member_offset(struct run *r, Class *cls, const char *name)
{
    uint32_t offset = vm_field_offset(cls, name);
    if (offset == UINT32_MAX) r->missing_member = 1;
    return offset;
}

/* Creates the MotionEvent reused for every touch and resolves what the loop calls. */
static int prepare_loop(struct run *r)
{
    VM *vm = r->vm;
    Class *motion = vm_find_class(vm, "Landroid/view/MotionEvent;"), *handler = vm_find_class(vm, "Landroid/os/Handler;");
    r->motion = new_pinned(r, motion);
    r->off_finished = member_offset(r, r->activity_cls, "henge_finished");
    r->off_action = member_offset(r, motion, "action");
    r->off_count = member_offset(r, motion, "count");
    r->off_ids = member_offset(r, motion, "ids");
    r->off_xs = member_offset(r, motion, "xs");
    r->off_ys = member_offset(r, motion, "ys");
    r->run_pending = handler ? vm_find_method(handler, "runPending", "()V") : NULL;
    Class *view = r->view ? vm_obj(vm, r->view)->cls : NULL;
    r->draw_frame = r->have_gl ? find_virtual(view, "henge_drawFrame", "()Z") : NULL;
    r->dispatch_touch = find_virtual(r->activity_cls, "dispatchTouchEvent", "(Landroid/view/MotionEvent;)Z");
    if (r->missing_member || !r->run_pending || (r->have_gl && !r->draw_frame) || !r->dispatch_touch)
        return fail_start(r, "henge's android classes lack a member the host needs");
    if (vm_init_class(r->t, handler) != 0)
        return fail_exception(r, "Handler", "Handler.<clinit> threw");
    return 0;
}

/* ---- the loop ---- */

static void apply_resize(struct run *r)
{
    int width = atomic_load(&r->h->width), height = atomic_load(&r->h->height);
    if (width <= 0 || height <= 0 || (width == r->width && height == r->height))
        return;
    r->width = r->h->window.width = width;
    r->height = r->h->window.height = height;
    surface_changed(r);
}

static void dispatch_touch(struct run *r, int action)
{
    VM *vm = r->vm;
    Object *e = vm_obj(vm, r->motion);
    e->u.words[r->off_action] = (uint32_t)action;
    e->u.words[r->off_count] = (uint32_t)r->touches.count;
    int32_t *ids = (int32_t *)vm_obj(vm, e->u.words[r->off_ids])->u.bytes;
    float *xs = (float *)vm_obj(vm, e->u.words[r->off_xs])->u.bytes;
    float *ys = (float *)vm_obj(vm, e->u.words[r->off_ys])->u.bytes;
    for (int i = 0; i < r->touches.count; i++) {
        ids[i] = r->touches.fingers[i].id;
        xs[i] = r->touches.fingers[i].x;
        ys[i] = r->touches.fingers[i].y;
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
    struct host_event event;
    while (host_next_event(r->h, &event)) {
        if (event.is_key) { dispatch_key(r, event.id, event.phase); continue; }
        int index, action = hr_touches_update(&r->touches, event.phase, event.id, event.x, event.y, &index);
        if (action < 0) continue;
        dispatch_touch(r, action);
        hr_touches_finish(&r->touches, event.phase, index);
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
        usleep(FRAME_INTERVAL_US);
    }
}

/* ---- the end ---- */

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
    int running = r->vm ? vm_stop_java_threads(r->t, STOP_TIMEOUT_MS) : 0;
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
}

void host_run_activity(vm_host *h)
{
    struct run r = {.h = h};
    struct henge_apk_manifest manifest;
    g_host = h;
    vm_android_log = android_log;
    vm_asset_reader = asset_reader;
    hr_window_from_surface = window_from_surface;
    if (load_apk(&r, &manifest) == 0 && create_activity(&r, manifest.launcher_activity) == 0 &&
        attach_view(&r) == 0 && prepare_loop(&r) == 0) {
        h->running = 1;
        vm_leave(r.t);
        host_start_result(h, 1, NULL);
        run_loop(&r);
        vm_enter(r.t);
        destroy_activity(&r);
    }
    teardown(&r);
}
