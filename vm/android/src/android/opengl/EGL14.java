package android.opengl;

import com.google.android.gles_jni.EGLNative;

public class EGL14 {
    public static final int EGL_DEFAULT_DISPLAY = 0;
    public static EGLContext EGL_NO_CONTEXT = new EGLContext(0);
    public static EGLDisplay EGL_NO_DISPLAY = new EGLDisplay(0);
    public static EGLSurface EGL_NO_SURFACE = new EGLSurface(0);

    public static final int
        EGL_SUCCESS = 0x3000, EGL_NOT_INITIALIZED = 0x3001, EGL_BAD_ACCESS = 0x3002, EGL_BAD_ALLOC = 0x3003,
        EGL_BAD_ATTRIBUTE = 0x3004, EGL_BAD_CONFIG = 0x3005, EGL_BAD_CONTEXT = 0x3006, EGL_BAD_CURRENT_SURFACE = 0x3007,
        EGL_BAD_DISPLAY = 0x3008, EGL_BAD_MATCH = 0x3009, EGL_BAD_NATIVE_PIXMAP = 0x300A, EGL_BAD_NATIVE_WINDOW = 0x300B,
        EGL_BAD_PARAMETER = 0x300C, EGL_BAD_SURFACE = 0x300D, EGL_CONTEXT_LOST = 0x300E,
        EGL_BUFFER_SIZE = 0x3020, EGL_ALPHA_SIZE = 0x3021, EGL_BLUE_SIZE = 0x3022, EGL_GREEN_SIZE = 0x3023, EGL_RED_SIZE = 0x3024,
        EGL_DEPTH_SIZE = 0x3025, EGL_STENCIL_SIZE = 0x3026, EGL_CONFIG_CAVEAT = 0x3027, EGL_CONFIG_ID = 0x3028, EGL_LEVEL = 0x3029,
        EGL_MAX_PBUFFER_HEIGHT = 0x302A, EGL_MAX_PBUFFER_PIXELS = 0x302B, EGL_MAX_PBUFFER_WIDTH = 0x302C,
        EGL_NATIVE_RENDERABLE = 0x302D, EGL_NATIVE_VISUAL_ID = 0x302E, EGL_NATIVE_VISUAL_TYPE = 0x302F,
        EGL_SAMPLES = 0x3031, EGL_SAMPLE_BUFFERS = 0x3032, EGL_SURFACE_TYPE = 0x3033, EGL_TRANSPARENT_TYPE = 0x3034,
        EGL_TRANSPARENT_BLUE_VALUE = 0x3035, EGL_TRANSPARENT_GREEN_VALUE = 0x3036, EGL_TRANSPARENT_RED_VALUE = 0x3037,
        EGL_NONE = 0x3038, EGL_BIND_TO_TEXTURE_RGB = 0x3039, EGL_BIND_TO_TEXTURE_RGBA = 0x303A, EGL_MIN_SWAP_INTERVAL = 0x303B,
        EGL_MAX_SWAP_INTERVAL = 0x303C, EGL_LUMINANCE_SIZE = 0x303D, EGL_ALPHA_MASK_SIZE = 0x303E, EGL_COLOR_BUFFER_TYPE = 0x303F,
        EGL_RENDERABLE_TYPE = 0x3040, EGL_MATCH_NATIVE_PIXMAP = 0x3041, EGL_CONFORMANT = 0x3042,
        EGL_SLOW_CONFIG = 0x3050, EGL_NON_CONFORMANT_CONFIG = 0x3051, EGL_TRANSPARENT_RGB = 0x3052, EGL_VENDOR = 0x3053,
        EGL_VERSION = 0x3054, EGL_EXTENSIONS = 0x3055, EGL_HEIGHT = 0x3056, EGL_WIDTH = 0x3057, EGL_LARGEST_PBUFFER = 0x3058,
        EGL_DRAW = 0x3059, EGL_READ = 0x305A, EGL_CORE_NATIVE_ENGINE = 0x305B, EGL_NO_TEXTURE = 0x305C, EGL_TEXTURE_RGB = 0x305D,
        EGL_TEXTURE_RGBA = 0x305E, EGL_TEXTURE_2D = 0x305F, EGL_TEXTURE_FORMAT = 0x3080, EGL_TEXTURE_TARGET = 0x3081,
        EGL_MIPMAP_TEXTURE = 0x3082, EGL_MIPMAP_LEVEL = 0x3083, EGL_BACK_BUFFER = 0x3084, EGL_SINGLE_BUFFER = 0x3085,
        EGL_RENDER_BUFFER = 0x3086, EGL_CLIENT_APIS = 0x308D, EGL_RGB_BUFFER = 0x308E, EGL_LUMINANCE_BUFFER = 0x308F,
        EGL_HORIZONTAL_RESOLUTION = 0x3090, EGL_VERTICAL_RESOLUTION = 0x3091, EGL_PIXEL_ASPECT_RATIO = 0x3092,
        EGL_SWAP_BEHAVIOR = 0x3093, EGL_BUFFER_PRESERVED = 0x3094, EGL_BUFFER_DESTROYED = 0x3095, EGL_CONTEXT_CLIENT_TYPE = 0x3097,
        EGL_CONTEXT_CLIENT_VERSION = 0x3098, EGL_MULTISAMPLE_RESOLVE = 0x3099, EGL_OPENGL_ES_API = 0x30A0, EGL_OPENVG_API = 0x30A1,
        EGL_OPENGL_API = 0x30A2,
        EGL_PBUFFER_BIT = 1, EGL_PIXMAP_BIT = 2, EGL_WINDOW_BIT = 4, EGL_SWAP_BEHAVIOR_PRESERVED_BIT = 0x400,
        EGL_OPENGL_ES_BIT = 1, EGL_OPENVG_BIT = 2, EGL_OPENGL_ES2_BIT = 4, EGL_OPENGL_BIT = 8;

    private static long of(EGLObjectHandle o) { return o.getNativeHandle(); }
    private static EGLSurface surface(long handle) { return handle == 0 ? EGL_NO_SURFACE : new EGLSurface(handle); }

    private static boolean configs(EGLDisplay display, int[] attributes, int attributesOffset, EGLConfig[] configs, int configsOffset,
                                   int size, int[] count, int countOffset) {
        if (configs != null && configsOffset + size > configs.length) throw new IllegalArgumentException("configs");
        long[] handles = configs == null ? null : new long[size];
        if (!EGLNative.chooseConfig(of(display), attributes, attributesOffset, handles, count, countOffset)) return false;
        for (int i = 0; handles != null && i < size && i < count[countOffset]; i++) configs[configsOffset + i] = new EGLConfig(handles[i]);
        return true;
    }

    public static int eglGetError() { return EGLNative.getError(); }
    public static EGLDisplay eglGetDisplay(int id) {
        long handle = EGLNative.getDisplay();
        return handle == 0 ? EGL_NO_DISPLAY : new EGLDisplay(handle);
    }
    public static boolean eglInitialize(EGLDisplay display, int[] major, int majorOffset, int[] minor, int minorOffset) {
        return EGLNative.initialize(of(display), major, majorOffset, minor, minorOffset);
    }
    public static boolean eglTerminate(EGLDisplay display) { return EGLNative.terminate(of(display)); }
    public static String eglQueryString(EGLDisplay display, int name) { return EGLNative.queryString(of(display), name); }
    public static boolean eglGetConfigs(EGLDisplay display, EGLConfig[] configs, int configsOffset, int size, int[] count, int countOffset) {
        return configs(display, null, 0, configs, configsOffset, size, count, countOffset);
    }
    public static boolean eglChooseConfig(EGLDisplay display, int[] attributes, int attributesOffset, EGLConfig[] configs, int configsOffset,
                                          int size, int[] count, int countOffset) {
        if (attributes == null) throw new IllegalArgumentException("attrib_list == null");
        return configs(display, attributes, attributesOffset, configs, configsOffset, size, count, countOffset);
    }
    public static boolean eglGetConfigAttrib(EGLDisplay display, EGLConfig config, int attribute, int[] value, int offset) {
        return EGLNative.getConfigAttrib(of(display), of(config), attribute, value, offset);
    }
    public static EGLSurface eglCreateWindowSurface(EGLDisplay display, EGLConfig config, Object window, int[] attributes, int offset) {
        EGLNative.checkWindow(window);
        return surface(EGLNative.createWindowSurface(of(display), of(config), attributes, offset));
    }
    public static EGLSurface eglCreatePbufferSurface(EGLDisplay display, EGLConfig config, int[] attributes, int offset) {
        return surface(EGLNative.createPbufferSurface(of(display), of(config), attributes, offset));
    }
    public static boolean eglDestroySurface(EGLDisplay display, EGLSurface surface) { return EGLNative.destroySurface(of(display), of(surface)); }
    public static boolean eglQuerySurface(EGLDisplay display, EGLSurface surface, int attribute, int[] value, int offset) {
        return EGLNative.querySurface(of(display), of(surface), attribute, value, offset);
    }
    public static boolean eglBindAPI(int api) { return EGLNative.bindAPI(api); }
    public static int eglQueryAPI() { return EGLNative.queryAPI(); }
    public static boolean eglWaitClient() { return EGLNative.waitGL(); }
    public static boolean eglReleaseThread() { return EGLNative.releaseThread(); }
    public static boolean eglSurfaceAttrib(EGLDisplay display, EGLSurface surface, int attribute, int value) {
        return EGLNative.surfaceAttrib(of(display), of(surface), attribute, value);
    }
    public static boolean eglBindTexImage(EGLDisplay display, EGLSurface surface, int buffer) { return false; }
    public static boolean eglReleaseTexImage(EGLDisplay display, EGLSurface surface, int buffer) { return false; }
    public static boolean eglSwapInterval(EGLDisplay display, int interval) { return EGLNative.swapInterval(of(display), interval); }
    public static EGLContext eglCreateContext(EGLDisplay display, EGLConfig config, EGLContext share, int[] attributes, int offset) {
        long handle = EGLNative.createContext(of(display), of(config), of(share), attributes, offset);
        return handle == 0 ? EGL_NO_CONTEXT : new EGLContext(handle);
    }
    public static boolean eglDestroyContext(EGLDisplay display, EGLContext context) { return EGLNative.destroyContext(of(display), of(context)); }
    public static boolean eglMakeCurrent(EGLDisplay display, EGLSurface draw, EGLSurface read, EGLContext context) {
        return EGLNative.makeCurrent(of(display), of(draw), of(read), of(context));
    }
    public static EGLContext eglGetCurrentContext() {
        long handle = EGLNative.currentContext();
        return handle == 0 ? EGL_NO_CONTEXT : new EGLContext(handle);
    }
    public static EGLSurface eglGetCurrentSurface(int which) { return surface(EGLNative.currentSurface(which)); }
    public static EGLDisplay eglGetCurrentDisplay() {
        long handle = EGLNative.currentDisplay();
        return handle == 0 ? EGL_NO_DISPLAY : new EGLDisplay(handle);
    }
    public static boolean eglQueryContext(EGLDisplay display, EGLContext context, int attribute, int[] value, int offset) {
        return EGLNative.queryContext(of(display), of(context), attribute, value, offset);
    }
    public static boolean eglWaitGL() { return EGLNative.waitGL(); }
    public static boolean eglWaitNative(int engine) { return EGLNative.waitNative(engine); }
    public static boolean eglSwapBuffers(EGLDisplay display, EGLSurface surface) { return EGLNative.swapBuffers(of(display), of(surface)); }
    public static boolean eglCopyBuffers(EGLDisplay display, EGLSurface surface, int pixmap) { return false; }
}
