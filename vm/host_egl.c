#include "host_egl.h"

#include <stddef.h>

extern void *henge_shim_lookup(const char *name);

/* Values from <EGL/egl.h>. */
enum {
    EGL_OPENGL_ES2_BIT = 4, EGL_WINDOW_BIT = 4,
    EGL_SURFACE_TYPE = 0x3033, EGL_NONE = 0x3038, EGL_RENDERABLE_TYPE = 0x3040,
    EGL_HEIGHT = 0x3056, EGL_WIDTH = 0x3057, EGL_CONTEXT_CLIENT_VERSION = 0x3098,
};

int egl_setup(struct egl *e, void *window, int gl_version, int *width, int *height)
{
    e->get_display = henge_shim_lookup("eglGetDisplay");
    e->initialize = henge_shim_lookup("eglInitialize");
    e->choose_config = henge_shim_lookup("eglChooseConfig");
    e->create_surface = henge_shim_lookup("eglCreateWindowSurface");
    e->create_context = henge_shim_lookup("eglCreateContext");
    e->make_current = henge_shim_lookup("eglMakeCurrent");
    e->swap = henge_shim_lookup("eglSwapBuffers");
    e->query_surface = henge_shim_lookup("eglQuerySurface");
    e->destroy_surface = henge_shim_lookup("eglDestroySurface");
    e->destroy_context = henge_shim_lookup("eglDestroyContext");
    if (!e->get_display || !e->create_surface || !e->create_context || !e->make_current || !e->swap || !window)
        return -1;
    e->dpy = e->get_display(NULL);
    e->initialize(e->dpy, NULL, NULL);
    const int cfg_attr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE};
    int n;
    e->choose_config(e->dpy, cfg_attr, &e->cfg, 1, &n);
    e->surf = e->create_surface(e->dpy, e->cfg, window, NULL);
    const int ctx_attr[] = {EGL_CONTEXT_CLIENT_VERSION, gl_version, EGL_NONE};
    e->ctx = e->create_context(e->dpy, e->cfg, NULL, ctx_attr);
    if (!e->surf || !e->ctx || !e->make_current(e->dpy, e->surf, e->surf, e->ctx))
        return -1;
    e->query_surface(e->dpy, e->surf, EGL_WIDTH, width);
    e->query_surface(e->dpy, e->surf, EGL_HEIGHT, height);
    return 0;
}

void egl_swap(struct egl *e)
{
    e->swap(e->dpy, e->surf);
}

void egl_teardown(struct egl *e)
{
    if (!e->dpy)
        return;
    if (e->make_current) e->make_current(e->dpy, NULL, NULL, NULL);
    if (e->surf && e->destroy_surface) e->destroy_surface(e->dpy, e->surf);
    if (e->ctx && e->destroy_context) e->destroy_context(e->dpy, e->ctx);
}
