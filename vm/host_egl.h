/* The host thread's EGL surface and context, through the shim's EGL entry points. */
#ifndef HENGE_HOST_EGL_H
#define HENGE_HOST_EGL_H

struct egl {
    void *dpy, *cfg, *ctx, *surf;
    void *(*get_display)(void *);
    int (*initialize)(void *, int *, int *);
    int (*choose_config)(void *, const int *, void **, int, int *);
    void *(*create_surface)(void *, void *, void *, const int *);
    void *(*create_context)(void *, void *, void *, const int *);
    int (*make_current)(void *, void *, void *, void *);
    int (*swap)(void *, void *);
    int (*query_surface)(void *, void *, int, int *);
    int (*destroy_surface)(void *, void *);
    int (*destroy_context)(void *, void *);
};

/* Makes a GLES context current on the calling thread and reports the surface size. On failure (-1)
 * the caller still calls egl_teardown. */
int egl_setup(struct egl *e, void *window, int gl_version, int *width, int *height);
void egl_swap(struct egl *e);
void egl_teardown(struct egl *e); /* safe on a zeroed struct */

#endif
