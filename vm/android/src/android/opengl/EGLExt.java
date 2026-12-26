package android.opengl;

public class EGLExt {
    public static final int EGL_CONTEXT_MAJOR_VERSION_KHR = 0x3098, EGL_CONTEXT_MINOR_VERSION_KHR = 0x30FB, EGL_CONTEXT_FLAGS_KHR = 0x30FC,
        EGL_OPENGL_ES3_BIT_KHR = 0x40, EGL_RECORDABLE_ANDROID = 0x3142;

    /** Frames are always shown as soon as they are swapped. */
    public static boolean eglPresentationTimeANDROID(EGLDisplay display, EGLSurface surface, long time) { return true; }
}
