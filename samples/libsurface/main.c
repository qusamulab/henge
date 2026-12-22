/* A render thread on a SurfaceView's window: what SDL, Godot and similar engines do with EGL. */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <android/native_window_jni.h>
#include <math.h>
#include <stdatomic.h>

static atomic_int stop;
static _Atomic float level = 0.5f;

JNIEXPORT void JNICALL Java_dev_henge_surface_SurfaceActivity_stopRendering(JNIEnv *env, jclass c) { (void)env; (void)c; stop = 1; }
JNIEXPORT void JNICALL Java_dev_henge_surface_SurfaceActivity_setLevel(JNIEnv *env, jclass c, jfloat x) { (void)env; (void)c; level = x; }

JNIEXPORT jint JNICALL Java_dev_henge_surface_SurfaceActivity_render(JNIEnv *env, jclass c, jobject surface)
{
    (void)c;
    ANativeWindow *window = ANativeWindow_fromSurface(env, surface);
    if (!window) return -1;
    EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(display, NULL, NULL)) return -2;
    static const EGLint config_attributes[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE};
    static const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLConfig config;
    EGLint count = 0;
    if (!eglChooseConfig(display, config_attributes, &config, 1, &count) || count < 1) return -3;
    EGLSurface target = eglCreateWindowSurface(display, config, window, NULL);
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
    if (target == EGL_NO_SURFACE || context == EGL_NO_CONTEXT || !eglMakeCurrent(display, target, target, context)) return -4;
    int frames = 0, failed = 0;
    while (!stop && !failed) {
        float green = 0.5f + 0.5f * sinf((float)frames * 0.05f);
        glClearColor(level, green, 0.25f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        unsigned char pixel[4] = {0};
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        if (fabsf((float)pixel[1] / 255 - green) > 0.02f) failed = -5;
        else if (!eglSwapBuffers(display, target)) failed = -6;
        frames++;
    }
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, target);
    ANativeWindow_release(window);
    return failed ? failed : frames;
}
