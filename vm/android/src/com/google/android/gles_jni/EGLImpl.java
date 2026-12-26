package com.google.android.gles_jni;

import javax.microedition.khronos.egl.EGL11;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.egl.EGLContext;
import javax.microedition.khronos.egl.EGLDisplay;
import javax.microedition.khronos.egl.EGLSurface;

public class EGLImpl implements EGL11 {
    private static long of(EGLDisplay d) { return d == null ? 0 : ((EGLDisplayImpl) d).handle; }
    private static long of(EGLConfig c) { return c == null ? 0 : ((EGLConfigImpl) c).handle; }
    private static long of(EGLContext c) { return c == null ? 0 : ((EGLContextImpl) c).handle; }
    private static long of(EGLSurface s) { return s == null ? 0 : ((EGLSurfaceImpl) s).handle; }
    private static EGLSurface surface(long handle) { return handle == 0 ? EGL_NO_SURFACE : new EGLSurfaceImpl(handle); }

    private static boolean configs(EGLDisplay display, int[] attributes, EGLConfig[] configs, int size, int[] count) {
        if (count == null || count.length < 1) throw new IllegalArgumentException("num_config");
        if (configs != null && configs.length < size) throw new IllegalArgumentException("configs");
        long[] handles = configs == null ? null : new long[size];
        if (!EGLNative.chooseConfig(of(display), attributes, 0, handles, count, 0)) return false;
        for (int i = 0; handles != null && i < size && i < count[0]; i++) configs[i] = new EGLConfigImpl(handles[i]);
        return true;
    }

    public boolean eglChooseConfig(EGLDisplay display, int[] attributes, EGLConfig[] configs, int size, int[] count) {
        return configs(display, attributes, configs, size, count);
    }
    public boolean eglGetConfigs(EGLDisplay display, EGLConfig[] configs, int size, int[] count) {
        return configs(display, null, configs, size, count);
    }
    public boolean eglCopyBuffers(EGLDisplay display, EGLSurface surface, Object pixmap) { return false; }
    public EGLContext eglCreateContext(EGLDisplay display, EGLConfig config, EGLContext share, int[] attributes) {
        long handle = EGLNative.createContext(of(display), of(config), of(share), attributes, 0);
        return handle == 0 ? EGL_NO_CONTEXT : new EGLContextImpl(handle);
    }
    public EGLSurface eglCreatePbufferSurface(EGLDisplay display, EGLConfig config, int[] attributes) {
        return surface(EGLNative.createPbufferSurface(of(display), of(config), attributes, 0));
    }
    public EGLSurface eglCreatePixmapSurface(EGLDisplay display, EGLConfig config, Object pixmap, int[] attributes) { return EGL_NO_SURFACE; }
    public EGLSurface eglCreateWindowSurface(EGLDisplay display, EGLConfig config, Object window, int[] attributes) {
        EGLNative.checkWindow(window);
        return surface(EGLNative.createWindowSurface(of(display), of(config), attributes, 0));
    }
    public boolean eglDestroyContext(EGLDisplay display, EGLContext context) { return EGLNative.destroyContext(of(display), of(context)); }
    public boolean eglDestroySurface(EGLDisplay display, EGLSurface surface) { return EGLNative.destroySurface(of(display), of(surface)); }
    public boolean eglGetConfigAttrib(EGLDisplay display, EGLConfig config, int attribute, int[] value) {
        return EGLNative.getConfigAttrib(of(display), of(config), attribute, value, 0);
    }
    public EGLContext eglGetCurrentContext() {
        long handle = EGLNative.currentContext();
        return handle == 0 ? EGL_NO_CONTEXT : new EGLContextImpl(handle);
    }
    public EGLDisplay eglGetCurrentDisplay() {
        long handle = EGLNative.currentDisplay();
        return handle == 0 ? EGL_NO_DISPLAY : new EGLDisplayImpl(handle);
    }
    public EGLSurface eglGetCurrentSurface(int which) { return surface(EGLNative.currentSurface(which)); }
    public EGLDisplay eglGetDisplay(Object nativeDisplay) {
        long handle = EGLNative.getDisplay();
        return handle == 0 ? EGL_NO_DISPLAY : new EGLDisplayImpl(handle);
    }
    public int eglGetError() { return EGLNative.getError(); }
    public boolean eglInitialize(EGLDisplay display, int[] majorMinor) {
        if (majorMinor != null && majorMinor.length < 2) throw new IllegalArgumentException("major_minor");
        return EGLNative.initialize(of(display), majorMinor, 0, majorMinor, 1);
    }
    public boolean eglMakeCurrent(EGLDisplay display, EGLSurface draw, EGLSurface read, EGLContext context) {
        return EGLNative.makeCurrent(of(display), of(draw), of(read), of(context));
    }
    public boolean eglQueryContext(EGLDisplay display, EGLContext context, int attribute, int[] value) {
        return EGLNative.queryContext(of(display), of(context), attribute, value, 0);
    }
    public String eglQueryString(EGLDisplay display, int name) { return EGLNative.queryString(of(display), name); }
    public boolean eglQuerySurface(EGLDisplay display, EGLSurface surface, int attribute, int[] value) {
        return EGLNative.querySurface(of(display), of(surface), attribute, value, 0);
    }
    public boolean eglSwapBuffers(EGLDisplay display, EGLSurface surface) { return EGLNative.swapBuffers(of(display), of(surface)); }
    public boolean eglTerminate(EGLDisplay display) { return EGLNative.terminate(of(display)); }
    public boolean eglWaitGL() { return EGLNative.waitGL(); }
    public boolean eglWaitNative(int engine, Object target) { return EGLNative.waitNative(engine); }
}
