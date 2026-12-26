package com.google.android.gles_jni;

/**
 * The runtime's EGL (app/HengeHost/Platform/EGLShim.m on iOS) as EGL10 and EGL14 both call it. Handles are
 * the native pointers. Without a platform EGL every call fails.
 *
 * Attribute lists start at an offset and must contain EGL_NONE; results go to an array element.
 */
public final class EGLNative {
    private EGLNative() {}

    public static native long getDisplay();
    public static native boolean initialize(long display, int[] major, int majorOffset, int[] minor, int minorOffset);
    public static native boolean terminate(long display);
    public static native boolean releaseThread();
    public static native boolean bindAPI(int api);
    public static native int queryAPI();
    public static native int getError();
    public static native String queryString(long display, int name);
    /** All configs if attributes is null. Fills at most configs.length handles. */
    public static native boolean chooseConfig(long display, int[] attributes, int offset, long[] configs, int[] count, int countOffset);
    public static native boolean getConfigAttrib(long display, long config, int attribute, int[] value, int offset);
    public static native long createContext(long display, long config, long share, int[] attributes, int offset);
    public static native boolean destroyContext(long display, long context);
    public static native boolean queryContext(long display, long context, int attribute, int[] value, int offset);
    /** On the window behind the shown SurfaceView. */
    public static native long createWindowSurface(long display, long config, int[] attributes, int offset);
    public static native long createPbufferSurface(long display, long config, int[] attributes, int offset);
    public static native boolean destroySurface(long display, long surface);
    public static native boolean querySurface(long display, long surface, int attribute, int[] value, int offset);
    public static native boolean surfaceAttrib(long display, long surface, int attribute, int value);
    public static native boolean makeCurrent(long display, long draw, long read, long context);
    public static native boolean swapInterval(long display, int interval);
    /** May wait for the display; other threads run meanwhile. */
    public static native boolean swapBuffers(long display, long surface);
    public static native boolean waitGL();
    public static native boolean waitNative(int engine);

    public static native long currentDisplay();
    public static native long currentContext();
    public static native long currentSurface(int which);

    /** The surface of an eglCreateWindowSurface window argument; throws if it is not one that can be drawn to. */
    public static void checkWindow(Object window) {
        android.view.Surface surface = android.view.Surface.henge_of(window);
        if (surface == null)
            throw new UnsupportedOperationException("eglCreateWindowSurface() can only be called with an instance of Surface, SurfaceView or SurfaceHolder at the moment.");
        if (!surface.isValid())
            throw new IllegalArgumentException("Make sure the SurfaceView or associated SurfaceHolder has a valid Surface");
    }
}
