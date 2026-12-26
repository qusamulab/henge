/* AInputQueue, AMotionEvent and AKeyEvent. */
#define _DARWIN_C_SOURCE
#include "../android.h"
#include "../linux.h"
#include "../shim.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct AInputQueue *hr_input_queue_new(void)
{
    struct AInputQueue *q = calloc(1, sizeof *q);
    if (!q)
        return NULL;
    if (pipe(q->pipe) != 0) {
        free(q);
        return NULL;
    }
    hr_set_nonblock(q->pipe[0]);
    hr_set_nonblock(q->pipe[1]);
    pthread_mutex_init(&q->lock, NULL);
    return q;
}

void hr_input_queue_free(struct AInputQueue *q)
{
    if (!q)
        return;
    for (size_t i = 0; i < q->nevents; i++)
        free(q->events[i]);
    free(q->events);
    close(q->pipe[0]);
    close(q->pipe[1]);
    pthread_mutex_destroy(&q->lock);
    free(q);
}

void hr_input_queue_push(struct AInputQueue *q, const struct AInputEvent *ev)
{
    struct AInputEvent *copy = malloc(sizeof *copy);
    if (!copy)
        return;
    *copy = *ev;
    pthread_mutex_lock(&q->lock);
    if (q->nevents == q->cap) {
        size_t cap = q->cap ? q->cap * 2 : 16;
        struct AInputEvent **n = realloc(q->events, cap * sizeof *n);
        if (!n) {
            pthread_mutex_unlock(&q->lock);
            free(copy);
            return;
        }
        q->events = n;
        q->cap = cap;
    }
    q->events[q->nevents++] = copy;
    pthread_mutex_unlock(&q->lock);
    char b = 1;
    (void)!write(q->pipe[1], &b, 1);
}

static void shim_input_attach(struct AInputQueue *q, struct ALooper *l, int ident, hr_looper_cb cb, void *data)
{
    q->looper = l;
    hr_looper_add_fd(l, q->pipe[0], ident, AL_EVENT_INPUT, cb, data);
}

static void shim_input_detach(struct AInputQueue *q)
{
    if (q->looper)
        hr_looper_remove_fd(q->looper, q->pipe[0]);
    q->looper = NULL;
}

static int shim_input_has_events(struct AInputQueue *q)
{
    pthread_mutex_lock(&q->lock);
    int has = q->nevents > 0;
    pthread_mutex_unlock(&q->lock);
    return has;
}

/* The event stays owned by the queue's caller until AInputQueue_finishEvent. */
static int shim_input_get_event(struct AInputQueue *q, struct AInputEvent **event)
{
    pthread_mutex_lock(&q->lock);
    if (q->nevents == 0) {
        pthread_mutex_unlock(&q->lock);
        return -L_EAGAIN;
    }
    *event = q->events[0];
    memmove(q->events, q->events + 1, (q->nevents - 1) * sizeof *q->events);
    q->nevents--;
    pthread_mutex_unlock(&q->lock);
    char b;
    (void)!read(q->pipe[0], &b, 1);
    return 0;
}

static int shim_input_pre_dispatch(struct AInputQueue *q, struct AInputEvent *event)
{
    (void)q;
    (void)event;
    return 0; /* no input method to offer it to first */
}

static void push_key(struct AInputQueue *q, const struct AInputEvent *from, int key_code, int action)
{
    struct AInputEvent key = {.type = AL_INPUT_TYPE_KEY, .source = from->source, .device = from->device, .key_code = key_code,
                              .action = action, .meta_state = from->meta_state, .down_time_ns = from->down_time_ns,
                              .event_time_ns = from->event_time_ns};
    hr_input_queue_push(q, &key);
}

/* Presses or releases the arrow keys that a controller's hat, or else its left stick, points at. */
static void push_arrows(struct AInputQueue *q, const struct AInputEvent *e, int handled)
{
    static const int keys[2][2] = {{AL_KEYCODE_DPAD_LEFT, AL_KEYCODE_DPAD_RIGHT}, {AL_KEYCODE_DPAD_UP, AL_KEYCODE_DPAD_DOWN}};
    for (int i = 0; i < 2; i++) {
        float value = e->axes[HENGE_PAD_HAT_X + i] != 0 ? e->axes[HENGE_PAD_HAT_X + i] : e->axes[HENGE_PAD_LX + i];
        int now = handled ? 0 : value <= -0.5f ? -1 : value >= 0.5f;
        signed char *held = &q->arrows[e->device - 1][i];
        if (now == *held) continue;
        struct AInputEvent from = *e;
        from.source = AL_SOURCE_KEYBOARD;
        if (*held) push_key(q, &from, keys[i][*held > 0], AL_KEY_ACTION_UP);
        if (now) push_key(q, &from, keys[i][now > 0], AL_KEY_ACTION_DOWN);
        *held = (signed char)now;
    }
}

static void shim_input_finish(struct AInputQueue *q, struct AInputEvent *event, int handled)
{
    if (event->source == AL_SOURCE_JOYSTICK) push_arrows(q, event, handled);
    if (event->type == AL_INPUT_TYPE_KEY && !handled) {
        /* What the framework does with keys the app leaves alone: Escape and B act as Back, A as the
         * D-pad's center, and Back (pressed and released) finishes the activity. */
        if (event->key_code == AL_KEYCODE_ESCAPE || event->key_code == AL_KEYCODE_BUTTON_B) {
            push_key(q, event, AL_KEYCODE_BACK, event->action);
        } else if (event->key_code == AL_KEYCODE_BUTTON_A) {
            push_key(q, event, AL_KEYCODE_DPAD_CENTER, event->action);
        } else if (event->key_code == AL_KEYCODE_BACK) {
            if (event->action == AL_KEY_ACTION_UP && q->back_down) hr_activity_finish(q->activity);
            q->back_down = event->action == AL_KEY_ACTION_DOWN;
        }
    }
    free(event);
}

static int shim_event_type(const struct AInputEvent *e) { return e->type; }
static int shim_event_source(const struct AInputEvent *e) { return e->source; }
static int shim_event_device(const struct AInputEvent *e) { return e->device; }

static int shim_motion_action(const struct AInputEvent *e) { return e->action; }
static int shim_zero(const struct AInputEvent *e) { (void)e; return 0; }
static int64_t shim_down_time(const struct AInputEvent *e) { return e->down_time_ns; }
static int64_t shim_event_time(const struct AInputEvent *e) { return e->event_time_ns; }
static size_t shim_pointer_count(const struct AInputEvent *e) { return (size_t)e->npointers; }

static int shim_pointer_id(const struct AInputEvent *e, size_t i)
{
    return i < (size_t)e->npointers ? e->pointers[i].id : 0;
}

static float shim_motion_x(const struct AInputEvent *e, size_t i) { return i < (size_t)e->npointers ? e->pointers[i].x : 0; }
static float shim_motion_y(const struct AInputEvent *e, size_t i) { return i < (size_t)e->npointers ? e->pointers[i].y : 0; }
static float shim_axis(const struct AInputEvent *e, int axis, size_t i)
{
    if (i >= (size_t)e->npointers) return 0;
    if (e->source != AL_SOURCE_JOYSTICK) return axis == 0 ? e->pointers[i].x : axis == 1 ? e->pointers[i].y : axis == 2 /* PRESSURE */;
    int pad = hr_pad_axis(axis);
    return pad < 0 ? 0 : e->axes[pad];
}
static float shim_one(const struct AInputEvent *e, size_t i) { (void)e; (void)i; return 1.0f; }
static float shim_zerof(const struct AInputEvent *e, size_t i) { (void)e; (void)i; return 0.0f; }
static float shim_offset(const struct AInputEvent *e) { (void)e; return 0.0f; }
static int shim_tool_type(const struct AInputEvent *e, size_t i) { (void)e; (void)i; return 1; /* FINGER */ }
static size_t shim_history_size(const struct AInputEvent *e) { (void)e; return 0; }
static int shim_meta_state(const struct AInputEvent *e) { return e->meta_state; }
static int shim_key_code(const struct AInputEvent *e) { return e->key_code; }

#define E HR_SHIM
const struct hr_shim_entry hr_shim_input[] = {
    E("AInputQueue_attachLooper", shim_input_attach),
    E("AInputQueue_detachLooper", shim_input_detach),
    E("AInputQueue_hasEvents", shim_input_has_events),
    E("AInputQueue_getEvent", shim_input_get_event),
    E("AInputQueue_preDispatchEvent", shim_input_pre_dispatch),
    E("AInputQueue_finishEvent", shim_input_finish),
    E("AInputEvent_getType", shim_event_type),
    E("AInputEvent_getSource", shim_event_source),
    E("AInputEvent_getDeviceId", shim_event_device),
    E("AMotionEvent_getAction", shim_motion_action),
    E("AMotionEvent_getFlags", shim_zero),
    E("AMotionEvent_getMetaState", shim_zero),
    E("AMotionEvent_getButtonState", shim_zero),
    E("AMotionEvent_getEdgeFlags", shim_zero),
    E("AMotionEvent_getDownTime", shim_down_time),
    E("AMotionEvent_getEventTime", shim_event_time),
    E("AMotionEvent_getXOffset", shim_offset),
    E("AMotionEvent_getYOffset", shim_offset),
    E("AMotionEvent_getPointerCount", shim_pointer_count),
    E("AMotionEvent_getPointerId", shim_pointer_id),
    E("AMotionEvent_getToolType", shim_tool_type),
    E("AMotionEvent_getX", shim_motion_x),
    E("AMotionEvent_getY", shim_motion_y),
    E("AMotionEvent_getRawX", shim_motion_x),
    E("AMotionEvent_getRawY", shim_motion_y),
    E("AMotionEvent_getAxisValue", shim_axis),
    E("AMotionEvent_getPressure", shim_one),
    E("AMotionEvent_getSize", shim_zerof),
    E("AMotionEvent_getHistorySize", shim_history_size),
    E("AKeyEvent_getAction", shim_motion_action),
    E("AKeyEvent_getKeyCode", shim_key_code),
    E("AKeyEvent_getFlags", shim_zero),
    E("AKeyEvent_getMetaState", shim_meta_state),
    E("AKeyEvent_getRepeatCount", shim_zero),
    E("AKeyEvent_getScanCode", shim_zero),
    E("AKeyEvent_getDownTime", shim_down_time),
    E("AKeyEvent_getEventTime", shim_event_time),
};
#undef E
const size_t hr_shim_input_count = sizeof hr_shim_input / sizeof hr_shim_input[0];
