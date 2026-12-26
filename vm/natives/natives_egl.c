/* EGL for Java (com.google.android.gles_jni.EGLNative, under both EGL10 and EGL14), on the EGL entry
 * points the platform registers with the shim. Handles are the native pointers. */
#include "natives.h"
#include "../../runtime/shim.h"

#include <stdio.h>

#define EGL_NONE 0x3038

typedef void *Handle;

/* Looks a function up once per call site. */
#define FN(var, name) static void *var; if (!var) var = henge_shim_lookup(name); if (!var) return 0
#define H(i) ((Handle)(uintptr_t)vm_wide(&a[i]))

static uint64_t from_handle(Handle h) { return (uint64_t)(uintptr_t)h; }

static int throw_argument(Thread *t, const char *what)
{
    vm_throw(t, "Ljava/lang/IllegalArgumentException;", what);
    return -1;
}

/* The element of an int[] a result goes to (NULL for a null array), or -1 with an exception pending. */
static int out(Thread *t, Ref array, uint32_t offset, int **p)
{
    Object *o = obj(t, array);
    *p = o ? (int *)o->u.bytes + offset : NULL;
    return o && offset >= o->length ? throw_argument(t, "length - offset < 1 < needed") : 0;
}

/* A {name, value, ..., EGL_NONE} list from an int[] (NULL for a null array), or -1 with an exception pending. */
static int attributes(Thread *t, Ref array, uint32_t offset, const int **p)
{
    Object *o = obj(t, array);
    *p = NULL;
    if (!o) return 0;
    const int *list = (const int *)o->u.bytes;
    for (uint64_t i = offset; i < o->length; i += 2)
        if (list[i] == EGL_NONE) { *p = list + offset; return 0; }
    return throw_argument(t, "attrib_list must contain EGL_NONE!");
}

NATIVE(egl_get_display) { UNUSED; FN(p, "eglGetDisplay"); return from_handle(((Handle (*)(Handle))p)(NULL)); }
NATIVE(egl_terminate) { (void)t; FN(p, "eglTerminate"); return (uint32_t)((int (*)(Handle))p)(H(0)); }
NATIVE(egl_release_thread) { UNUSED; FN(p, "eglReleaseThread"); return (uint32_t)((int (*)(void))p)(); }
NATIVE(egl_bind_api) { (void)t; FN(p, "eglBindAPI"); return (uint32_t)((int (*)(int))p)((int)a[0]); }
NATIVE(egl_query_api) { UNUSED; FN(p, "eglQueryAPI"); return (uint32_t)((int (*)(void))p)(); }
NATIVE(egl_get_error) { UNUSED; FN(p, "eglGetError"); return (uint32_t)((int (*)(void))p)(); }

NATIVE(egl_initialize)
{
    FN(p, "eglInitialize");
    int *major, *minor;
    if (out(t, a[2], a[3], &major) || out(t, a[4], a[5], &minor)) return 0;
    return (uint32_t)((int (*)(Handle, int *, int *))p)(H(0), major, minor);
}

NATIVE(egl_query_string)
{
    FN(p, "eglQueryString");
    const char *s = ((const char *(*)(Handle, int))p)(H(0), (int)a[2]);
    return s ? vm_new_string_utf8(t, s) : 0;
}

/* (display, attributes, offset, configs, count, countOffset) */
NATIVE(egl_choose_config)
{
    FN(choose, "eglChooseConfig");
    FN(all, "eglGetConfigs");
    const int *list;
    int *count;
    if (attributes(t, a[2], a[3], &list) || out(t, a[5], a[6], &count)) return 0;
    if (!count) return (uint32_t)(throw_argument(t, "num_config == null") + 1);
    Object *configs = obj(t, a[4]);
    Handle *handles = configs ? (Handle *)(void *)configs->u.bytes : NULL; /* a long[] */
    int size = configs ? (int)configs->length : 0;
    if (!a[2]) return (uint32_t)((int (*)(Handle, Handle *, int, int *))all)(H(0), handles, size, count);
    return (uint32_t)((int (*)(Handle, const int *, Handle *, int, int *))choose)(H(0), list, handles, size, count);
}

/* (display, object, attribute, value, offset): eglGetConfigAttrib, eglQueryContext and eglQuerySurface */
static uint64_t query(Thread *t, uint32_t *a, void *p)
{
    int *value;
    if (out(t, a[5], a[6], &value)) return 0;
    if (!value) return (uint32_t)(throw_argument(t, "value == null") + 1);
    return (uint32_t)((int (*)(Handle, Handle, int, int *))p)(H(0), H(2), (int)a[4], value);
}
NATIVE(egl_get_config_attrib) { FN(p, "eglGetConfigAttrib"); return query(t, a, p); }
NATIVE(egl_query_context) { FN(p, "eglQueryContext"); return query(t, a, p); }
NATIVE(egl_query_surface) { FN(p, "eglQuerySurface"); return query(t, a, p); }

NATIVE(egl_create_context)
{
    FN(p, "eglCreateContext");
    const int *list;
    if (attributes(t, a[6], a[7], &list)) return 0;
    return from_handle(((Handle (*)(Handle, Handle, Handle, const int *))p)(H(0), H(2), H(4), list));
}

NATIVE(egl_create_window_surface)
{
    FN(p, "eglCreateWindowSurface");
    const int *list;
    if (attributes(t, a[4], a[5], &list) || !vm_window) return 0;
    return from_handle(((Handle (*)(Handle, Handle, Handle, const int *))p)(H(0), H(2), vm_window->native_window(), list));
}

NATIVE(egl_create_pbuffer_surface)
{
    FN(p, "eglCreatePbufferSurface");
    const int *list;
    if (attributes(t, a[4], a[5], &list)) return 0;
    return from_handle(((Handle (*)(Handle, Handle, const int *))p)(H(0), H(2), list));
}

NATIVE(egl_destroy_context) { (void)t; FN(p, "eglDestroyContext"); return (uint32_t)((int (*)(Handle, Handle))p)(H(0), H(2)); }
NATIVE(egl_destroy_surface) { (void)t; FN(p, "eglDestroySurface"); return (uint32_t)((int (*)(Handle, Handle))p)(H(0), H(2)); }
NATIVE(egl_surface_attrib) { (void)t; FN(p, "eglSurfaceAttrib"); return (uint32_t)((int (*)(Handle, Handle, int, int))p)(H(0), H(2), (int)a[4], (int)a[5]); }
NATIVE(egl_make_current) { (void)t; FN(p, "eglMakeCurrent"); return (uint32_t)((int (*)(Handle, Handle, Handle, Handle))p)(H(0), H(2), H(4), H(6)); }
NATIVE(egl_swap_interval) { (void)t; FN(p, "eglSwapInterval"); return (uint32_t)((int (*)(Handle, int))p)(H(0), (int)a[2]); }

NATIVE(egl_swap_buffers)
{
    FN(p, "eglSwapBuffers");
    Handle display = H(0), surface = H(2);
    unsigned depth = vm_suspend(t); /* may wait for the display */
    int ok = ((int (*)(Handle, Handle))p)(display, surface);
    vm_resume(t, depth);
    return (uint32_t)ok;
}

NATIVE(egl_wait_gl) { UNUSED; FN(p, "eglWaitGL"); return (uint32_t)((int (*)(void))p)(); }
NATIVE(egl_wait_native) { (void)t; FN(p, "eglWaitNative"); return (uint32_t)((int (*)(int))p)((int)a[0]); }
NATIVE(egl_current_display) { UNUSED; FN(p, "eglGetCurrentDisplay"); return from_handle(((Handle (*)(void))p)()); }
NATIVE(egl_current_context) { UNUSED; FN(p, "eglGetCurrentContext"); return from_handle(((Handle (*)(void))p)()); }
NATIVE(egl_current_surface) { (void)t; FN(p, "eglGetCurrentSurface"); return from_handle(((Handle (*)(int))p)((int)a[0])); }

void vm_register_egl_natives(VM *vm)
{
#define EG(name, proto, fn) R("Lcom/google/android/gles_jni/EGLNative;", name, proto, fn)
    EG("getDisplay", "()J", egl_get_display); EG("initialize", "(J[II[II)Z", egl_initialize);
    EG("terminate", "(J)Z", egl_terminate); EG("releaseThread", "()Z", egl_release_thread);
    EG("bindAPI", "(I)Z", egl_bind_api); EG("queryAPI", "()I", egl_query_api);
    EG("getError", "()I", egl_get_error); EG("queryString", "(JI)Ljava/lang/String;", egl_query_string);
    EG("chooseConfig", "(J[II[J[II)Z", egl_choose_config); EG("getConfigAttrib", "(JJI[II)Z", egl_get_config_attrib);
    EG("createContext", "(JJJ[II)J", egl_create_context); EG("destroyContext", "(JJ)Z", egl_destroy_context);
    EG("queryContext", "(JJI[II)Z", egl_query_context);
    EG("createWindowSurface", "(JJ[II)J", egl_create_window_surface);
    EG("createPbufferSurface", "(JJ[II)J", egl_create_pbuffer_surface);
    EG("destroySurface", "(JJ)Z", egl_destroy_surface); EG("querySurface", "(JJI[II)Z", egl_query_surface);
    EG("surfaceAttrib", "(JJII)Z", egl_surface_attrib); EG("makeCurrent", "(JJJJ)Z", egl_make_current);
    EG("swapInterval", "(JI)Z", egl_swap_interval); EG("swapBuffers", "(JJ)Z", egl_swap_buffers);
    EG("waitGL", "()Z", egl_wait_gl); EG("waitNative", "(I)Z", egl_wait_native);
    EG("currentDisplay", "()J", egl_current_display); EG("currentContext", "()J", egl_current_context);
    EG("currentSurface", "(I)J", egl_current_surface);
}
