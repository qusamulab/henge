/* The host thread: runs an APK's launcher Activity on henge-vm. One thread does everything an Android
 * app has several threads for (UI, GL, handlers): it creates the activity and then loops { window size,
 * input, Handler callbacks, layout, onDrawFrame, repainting views }. The window itself (layout, the
 * SurfaceView's surface, EGL) is Java code: android.view.ViewRoot and android.opengl.GLSurfaceView. */
#include "host_internal.h"
#include "henge/apk.h"
#include "henge/jni.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MAX_DEX 31
#define FRAME_INTERVAL_US 4000
#define DISPLAY_INTERVAL_NS 16666667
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

static void *native_window(void) { return g_host->opts.window ? g_host->opts.window : &g_host->window; }

static void place_surface(int x, int y, int width, int height)
{
    vm_host *h = g_host;
    h->window.width = width;
    h->window.height = height;
    if (h->opts.place_surface) h->opts.place_surface(h->opts.layer, x, y, width, height, h->opts.user);
}

static uint64_t monotonic_ns(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }

/* Any thread for the surface's plane; the host thread for the window's. */
static void show(int plane, const uint32_t *argb, int width, int height)
{
    vm_host *h = g_host;
    h->opts.present(h->opts.layer, plane, argb, width, height, h->opts.user);
    if (plane != VM_HOST_PLANE_SURFACE || !argb) return;
    /* unlockCanvasAndPost keeps a render loop at the display's rate */
    static _Atomic uint64_t next_frame;
    uint64_t now = monotonic_ns(), next = next_frame;
    if (next > now && next - now <= DISPLAY_INTERVAL_NS) usleep((useconds_t)((next - now) / 1000));
    else next = now;
    next_frame = next + DISPLAY_INTERVAL_NS;
}

static int can_show(void) { return g_host->opts.present != NULL; }

static const struct vm_window window = {native_window, place_surface, show, can_show};

/* ANativeWindow_fromSurface. env and surface come from native code, so this goes through JNI. */
static struct ANativeWindow *window_from_surface(void *jni, void *surface)
{
    JNIEnv *env = jni;
    jclass cls = (*env)->GetObjectClass(env, surface);
    jfieldID valid = cls ? (*env)->GetFieldID(env, cls, "valid", "Z") : NULL;
    int usable = valid && (*env)->GetBooleanField(env, surface, valid);
    (*env)->DeleteLocalRef(env, cls);
    return usable ? native_window() : NULL;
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

#define MAX_EXTRA_ARGS 9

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
    uint32_t args[1 + MAX_EXTRA_ARGS] = {self};
    for (int i = 0; i < nextra && i < MAX_EXTRA_ARGS; i++) args[1 + i] = extra[i];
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
    int width, height, meta_state, resumed;
    Class *activity_cls;
    Ref activity, motion; /* pinned */

    /* Members resolved once: the loop runs every frame (~250/s) and on every touch. */
    uint32_t off_finished, off_action, off_count, off_ids, off_xs, off_ys, off_event_time, off_down_time;
    Method *run_pending, *update, *draw_frame, *draw, *dispatch_touch, *uptime;
    int missing_member;

    struct hr_touches touches;
    int64_t touch_down_ms;
    int pad_generation;
    char pads[HENGE_PADS][HENGE_PAD_NAME]; /* as the InputDevice class knows them */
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

/* Tells android.view.InputDevice about controllers that came or went. */
static void update_pads(struct run *r)
{
    int generation = hr_pad_generation();
    if (generation == r->pad_generation) return;
    r->pad_generation = generation;
    Class *device = vm_find_class(r->vm, "Landroid/view/InputDevice;");
    Method *connect = vm_find_method(device, "henge_connect", "(ILjava/lang/String;)V");
    if (vm_init_class(r->t, device) != 0) { report_exception(r->h, r->t, "InputDevice"); return; }
    for (uint32_t pad = 0; pad < HENGE_PADS; pad++) {
        char name[HENGE_PAD_NAME];
        int connected = henge_pad_name((int)pad, name);
        if (strcmp(name, r->pads[pad]) == 0) continue;
        memcpy(r->pads[pad], name, sizeof name);
        vm_invoke(r->t, connect, (uint32_t[]){pad, connected ? vm_new_string_utf8(r->t, name) : 0});
        if (r->t->exception) report_exception(r->h, r->t, "InputDeviceListener");
    }
}

static int resize(struct run *r, int width, int height)
{
    r->width = width;
    r->height = height;
    return call_activity(r, "henge_resize", "(IIF)V", (uint32_t[]){(uint32_t)width, (uint32_t)height, f2u(r->h->opts.density)}, 3);
}

/* android.content.res.Resources describes the display before the app's first line runs. */
static int set_display(struct run *r)
{
    Class *cls = vm_find_class(r->vm, "Landroid/content/res/Resources;");
    if (vm_init_class(r->t, cls) != 0)
        return fail_exception(r, "Resources", "Resources.<clinit> threw");
    Ref system = (Ref)vm_invoke(r->t, vm_find_method(cls, "getSystem", "()Landroid/content/res/Resources;"), NULL);
    vm_invoke(r->t, vm_find_method(cls, "henge_setDisplay", "(IIF)V"),
              (uint32_t[]){system, (uint32_t)r->h->opts.width, (uint32_t)r->h->opts.height, f2u(r->h->opts.density)});
    return r->t->exception ? fail_exception(r, "Resources", "could not set the display metrics") : 0;
}

/* Constructs the launcher Activity, takes it through onCreate, onStart and onResume, and shows its window. */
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
    update_pads(r); /* so that onCreate finds them */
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
    r->resumed = 1;
    if (!resize(r, r->h->opts.width, r->h->opts.height)) /* lays the views out and creates the surface */
        return fail_start(r, "the content view threw");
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
    r->off_event_time = member_offset(r, motion, "eventTime");
    r->off_down_time = member_offset(r, motion, "downTime");
    r->run_pending = vm_find_method(handler, "runPending", "()V");
    r->update = vm_find_method(r->activity_cls, "henge_update", "()V");
    r->draw_frame = vm_find_method(r->activity_cls, "henge_drawFrame", "()V");
    r->draw = vm_find_method(r->activity_cls, "henge_draw", "()V");
    r->dispatch_touch = find_virtual(r->activity_cls, "dispatchTouchEvent", "(Landroid/view/MotionEvent;)Z");
    Class *clock = vm_find_class(vm, "Landroid/os/SystemClock;");
    r->uptime = vm_find_method(clock, "uptimeMillis", "()J");
    if (r->missing_member || !r->uptime || !r->run_pending || !r->update || !r->draw_frame || !r->draw || !r->dispatch_touch)
        return fail_start(r, "henge's android classes lack a member the host needs");
    if (vm_init_class(r->t, handler) != 0)
        return fail_exception(r, "Handler", "Handler.<clinit> threw");
    if (vm_init_class(r->t, clock) != 0)
        return fail_exception(r, "SystemClock", "SystemClock.<clinit> threw");
    return 0;
}

/* ---- the loop ---- */

static void apply_resize(struct run *r)
{
    int width = atomic_load(&r->h->width), height = atomic_load(&r->h->height);
    if (width <= 0 || height <= 0 || (width == r->width && height == r->height))
        return;
    resize(r, width, height);
}

/* SystemClock.uptimeMillis() */
static int64_t uptime_ms(struct run *r)
{
    int64_t ms = (int64_t)vm_invoke(r->t, r->uptime, NULL);
    r->t->exception = 0;
    return ms;
}

static void dispatch_touch(struct run *r, int action)
{
    VM *vm = r->vm;
    Object *e = vm_obj(vm, r->motion);
    e->u.words[r->off_action] = (uint32_t)action;
    e->u.words[r->off_count] = (uint32_t)r->touches.count;
    int64_t now = uptime_ms(r);
    if (action == HR_MOTION_DOWN) r->touch_down_ms = now;
    memcpy(&e->u.words[r->off_event_time], &now, sizeof now);
    memcpy(&e->u.words[r->off_down_time], &r->touch_down_ms, sizeof now);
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

static void dispatch_key(struct run *r, const struct host_event *e)
{
    int is_pad = e->kind == HOST_PAD_BUTTON;
    if (!is_pad) r->meta_state = hr_key_meta(r->meta_state, e->id, e->phase);
    uint32_t args[] = {!e->phase, (uint32_t)e->id, is_pad ? 0 : (uint32_t)r->meta_state,
                       is_pad ? (uint32_t)e->pad + 1 : 0, is_pad ? AL_SOURCE_GAMEPAD : AL_SOURCE_KEYBOARD};
    call_activity(r, "henge_key", "(IIIII)V", args, 5);
}

static void dispatch_axes(struct run *r, const struct host_event *e)
{
    uint32_t args[1 + HENGE_PAD_AXES] = {(uint32_t)e->pad + 1};
    for (int i = 0; i < HENGE_PAD_AXES; i++) args[1 + i] = f2u(e->axes[i]);
    call_activity(r, "henge_joystick", "(IFFFFFFFF)V", args, 1 + HENGE_PAD_AXES);
}

static void pump_events(struct run *r)
{
    struct host_event event;
    while (host_next_event(r->h, &event)) {
        if (event.kind == HOST_PAD_AXES) { dispatch_axes(r, &event); continue; }
        if (event.kind != HOST_TOUCH) { dispatch_key(r, &event); continue; }
        int index, action = hr_touches_update(&r->touches, event.phase, event.id, event.x, event.y, &index);
        if (action < 0) continue;
        dispatch_touch(r, action);
        hr_touches_finish(&r->touches, event.phase, index);
    }
}

/* Runs one step of the loop. Returns 0 if it threw. */
static int step(struct run *r, Method *m, const char *what)
{
    vm_invoke(r->t, m, (uint32_t[]){r->activity});
    if (r->t->exception) report_exception(r->h, r->t, what);
    else return 1;
    return 0;
}

/* One turn of the loop, with the VM entered. Returns 0 when the activity is done or threw. */
static int run_frame(struct run *r)
{
    update_pads(r);
    apply_resize(r);
    pump_events(r);
    return step(r, r->run_pending, "Handler") && step(r, r->update, "layout") && step(r, r->draw_frame, "onDrawFrame") &&
           step(r, r->draw, "onDraw") && !(vm_obj(r->vm, r->activity)->u.words[r->off_finished] & 0xff);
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
    call_activity(r, "henge_destroySurface", "()V", NULL, 0);
    call_activity(r, "henge_stop", "()V", NULL, 0);
    call_activity(r, "henge_destroy", "()V", NULL, 0);
}

/* Releases whatever the run got as far as creating. */
static void teardown(struct run *r)
{
    vm_host *h = r->h;
    if (r->t && r->t->lock_depth && r->resumed && !h->running) /* the start failed: a surface may exist already */
        call_activity(r, "henge_destroySurface", "()V", NULL, 0);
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
    vm_window = NULL;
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
    vm_window = &window;
    if (load_apk(&r, &manifest) == 0 && set_display(&r) == 0 && create_activity(&r, manifest.launcher_activity) == 0 &&
        prepare_loop(&r) == 0) {
        h->running = 1;
        vm_leave(r.t);
        host_start_result(h, 1, NULL);
        run_loop(&r);
        vm_enter(r.t);
        destroy_activity(&r);
    }
    teardown(&r);
}
