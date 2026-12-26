/* Platform-facing Dalvik Activity host API. */
#ifndef HENGE_VM_HOST_H
#define HENGE_VM_HOST_H
#include <stddef.h>
#include <stdint.h>
typedef struct vm_host vm_host;

/* The two images above the GLES surface, bottom first: what the app draws into its SurfaceView with a
 * Canvas, and the views of the Activity. */
enum vm_host_plane { VM_HOST_PLANE_SURFACE, VM_HOST_PLANE_WINDOW };

/* The callbacks run on guest threads. `layer` is the option below. */
struct vm_host_opts {
    const char *apk_path;
    void *window;        /* struct ANativeWindow* (runtime/android.h) backing the SurfaceView */
    int width, height;   /* window size in pixels */
    float density;       /* pixels per dp; 0 = 1 */
    void *layer;         /* CAEAGLLayer if window == NULL; owned stand-in ANativeWindow */
    /* Shows premultiplied ARGB pixels (valid during the call) on a plane; argb NULL hides it. Without this
     * callback views and canvases are not drawn. */
    void (*present)(void *layer, int plane, const uint32_t *argb, int width, int height, void *user);
    /* Moves the GLES surface and VM_HOST_PLANE_SURFACE within the window. The layer must have its new size
     * on return. NULL: the surface always fills the window. */
    void (*place_surface)(void *layer, int x, int y, int width, int height, void *user);
    void (*log)(int prio, const char *tag, const char *msg, void *user); /* android.util.Log and uncaught exceptions */
    void *user;
};

/* Starts the activity on its own thread and returns once onCreate and the first surface callbacks have run
 * (NULL with a message in err on failure). */
vm_host *vm_host_start(const struct vm_host_opts *opts, char *err, size_t errlen);
void vm_host_touch(vm_host *h, int phase, int id, float x, float y); /* phase: 0 down 1 move 2 up 3 cancel */
void vm_host_key(vm_host *h, int key_code, int down); /* key_code: henge_key_code() or HENGE_KEY_BACK */
/* As henge_activity_pad_button and henge_activity_pad_axes (henge.h). */
void vm_host_pad_button(vm_host *h, int pad, int key_code, int down);
void vm_host_pad_axes(vm_host *h, int pad, const float *axes);
void vm_host_stop(vm_host *h); /* onPause / onStop / onDestroy, joins the thread */
int vm_host_running(vm_host *h); /* 0 once the activity finished or threw; still call vm_host_stop */

void vm_host_resize(vm_host *host, int width, int height);

#endif
