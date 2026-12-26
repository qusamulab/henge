/* Minimal NativeActivity (native_app_glue): records which lifecycle events android_main saw. */
#include <android/log.h>
#include <android/native_window.h>
#include <android/asset_manager.h>
#include <android/input.h>
#include <android_native_app_glue.h>
#include <stdlib.h>

enum { STAGE_MAIN = 1, STAGE_WINDOW = 2, STAGE_FOCUS = 4, STAGE_DESTROY = 8 };
static volatile int g_stage;

static volatile int g_touches, g_pointers, g_asset_len = -1;
static volatile float g_last_x, g_last_y;
static volatile int g_last_action;
static volatile float g_axes[4]; /* X, HAT_Y, RZ, GAS of the last joystick event */
static volatile int g_device;
static volatile int g_keys, g_last_key; /* last key: code | action << 8 | meta state << 12 */

int native_stage(void) { return g_stage; }
int native_touches(void) { return g_touches; }
int native_pointers(void) { return g_pointers; }
int native_last_action(void) { return g_last_action; }
float native_last_x(void) { return g_last_x; }
float native_last_y(void) { return g_last_y; }
float native_axis(int i) { return g_axes[i]; }
int native_device(void) { return g_device; }
int native_keys(void) { return g_keys; }
int native_last_key(void) { return g_last_key; }
int native_asset_len(void) { return g_asset_len; }

static int32_t on_input(struct android_app *app, AInputEvent *ev) {
    g_device = AInputEvent_getDeviceId(ev);
    if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_KEY) {
        int code = AKeyEvent_getKeyCode(ev);
        g_last_key = code | AKeyEvent_getAction(ev) << 8 | AKeyEvent_getMetaState(ev) << 12;
        g_keys++;
        if (code == AKEYCODE_Q) ANativeActivity_finish(app->activity);
        return code != AKEYCODE_BACK && code != AKEYCODE_ESCAPE && code != AKEYCODE_BUTTON_A && code != AKEYCODE_BUTTON_B;
    }
    if (AInputEvent_getType(ev) != AINPUT_EVENT_TYPE_MOTION) return 0;
    if ((AInputEvent_getSource(ev) & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) {
        g_axes[0] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_X, 0);
        g_axes[1] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_HAT_Y, 0);
        g_axes[2] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_RZ, 0);
        g_axes[3] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_GAS, 0);
        g_touches++;
        return g_axes[0] == 0; /* leaves the left stick to the framework */
    }
    g_last_action = AMotionEvent_getAction(ev);
    g_pointers = (int)AMotionEvent_getPointerCount(ev);
    g_last_x = AMotionEvent_getX(ev, 0);
    g_last_y = AMotionEvent_getY(ev, 0);
    g_touches++;
    return 1;
}

static void on_cmd(struct android_app *app, int32_t cmd) {
    switch (cmd) {
    case APP_CMD_INIT_WINDOW:
        __android_log_print(ANDROID_LOG_INFO, "henge", "window %dx%d", ANativeWindow_getWidth(app->window),
                            ANativeWindow_getHeight(app->window));
        g_stage |= STAGE_WINDOW;
        break;
    case APP_CMD_GAINED_FOCUS: g_stage |= STAGE_FOCUS; break;
    case APP_CMD_DESTROY: g_stage |= STAGE_DESTROY; break;
    }
}

void android_main(struct android_app *app) {
    app->onAppCmd = on_cmd;
    app->onInputEvent = on_input;
    AAsset *a = AAssetManager_open(app->activity->assetManager, "hello.txt", AASSET_MODE_BUFFER);
    if (a) {
        g_asset_len = (int)AAsset_getLength(a);
        AAsset_close(a);
    }
    __android_log_print(ANDROID_LOG_INFO, "henge", "android_main");
    g_stage |= STAGE_MAIN;
    for (;;) {
        int events;
        struct android_poll_source *src;
        while (ALooper_pollOnce(-1, NULL, &events, (void **)&src) >= 0) {
            if (src) src->process(app, src);
            if (app->destroyRequested) return;
        }
    }
}
