/* ANativeWindow and the ANativeActivity requests henge ignores. */
#define _DARWIN_C_SOURCE
#include "../android.h"
#include "../shim.h"

static int shim_window_width(struct ANativeWindow *w) { return w->width; }
static int shim_window_height(struct ANativeWindow *w) { return w->height; }
static int shim_window_format(struct ANativeWindow *w) { return w->format; }
static void shim_window_ref(struct ANativeWindow *w) { (void)w; }

static int shim_window_set_buffers_geometry(struct ANativeWindow *w, int width, int height, int format)
{
    if (width > 0 && height > 0) {
        w->width = width;
        w->height = height;
    }
    if (format > 0)
        w->format = format;
    return 0;
}

static void shim_activity_noop(struct hr_native_activity *a, ...)
{
    (void)a; /* ANativeActivity_finish / setWindowFlags / setWindowFormat: nothing to ask the OS for */
}

#define E HR_SHIM
const struct hr_shim_entry hr_shim_window[] = {
    E("ANativeWindow_getWidth", shim_window_width),
    E("ANativeWindow_getHeight", shim_window_height),
    E("ANativeWindow_getFormat", shim_window_format),
    E("ANativeWindow_acquire", shim_window_ref),
    E("ANativeWindow_release", shim_window_ref),
    E("ANativeWindow_setBuffersGeometry", shim_window_set_buffers_geometry),
    E("ANativeActivity_finish", shim_activity_noop),
    E("ANativeActivity_setWindowFlags", shim_activity_noop),
    E("ANativeActivity_setWindowFormat", shim_activity_noop),
};
#undef E
const size_t hr_shim_window_count = sizeof hr_shim_window / sizeof hr_shim_window[0];
