package android.opengl;

import android.view.SurfaceHolder;
import android.view.SurfaceView;
import java.util.ArrayList;
import javax.microedition.khronos.egl.EGL10;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.egl.EGLContext;
import javax.microedition.khronos.egl.EGLDisplay;
import javax.microedition.khronos.egl.EGLSurface;
import javax.microedition.khronos.opengles.GL;
import javax.microedition.khronos.opengles.GL10;

/** Has no thread of its own: the renderer runs on the main thread, which the host calls between events. */
public class GLSurfaceView extends SurfaceView implements SurfaceHolder.Callback2 {
    public static final int RENDERMODE_WHEN_DIRTY = 0, RENDERMODE_CONTINUOUSLY = 1;
    public static final int DEBUG_CHECK_GL_ERROR = 1, DEBUG_LOG_GL_CALLS = 2;

    public interface Renderer {
        void onSurfaceCreated(GL10 gl, EGLConfig config);
        void onSurfaceChanged(GL10 gl, int width, int height);
        void onDrawFrame(GL10 gl);
    }
    public interface EGLConfigChooser {
        EGLConfig chooseConfig(EGL10 egl, EGLDisplay display);
    }
    public interface EGLContextFactory {
        EGLContext createContext(EGL10 egl, EGLDisplay display, EGLConfig config);
        void destroyContext(EGL10 egl, EGLDisplay display, EGLContext context);
    }
    public interface EGLWindowSurfaceFactory {
        EGLSurface createWindowSurface(EGL10 egl, EGLDisplay display, EGLConfig config, Object window);
        void destroySurface(EGL10 egl, EGLDisplay display, EGLSurface surface);
    }
    public interface GLWrapper {
        GL wrap(GL gl);
    }

    private static final int EGL_CONTEXT_CLIENT_VERSION = 0x3098, EGL_OPENGL_ES2_BIT = 4, EGL_OPENGL_ES3_BIT = 0x40;

    /** The config with exactly these color sizes, or else the best one that has at least them. */
    private final class SizeChooser implements EGLConfigChooser {
        private final int red, green, blue, alpha, depth, stencil;

        SizeChooser(int red, int green, int blue, int alpha, int depth, int stencil) {
            this.red = red; this.green = green; this.blue = blue; this.alpha = alpha; this.depth = depth; this.stencil = stencil;
        }
        private int get(EGL10 egl, EGLDisplay display, EGLConfig config, int attribute) {
            int[] value = new int[1];
            return egl.eglGetConfigAttrib(display, config, attribute, value) ? value[0] : 0;
        }
        public EGLConfig chooseConfig(EGL10 egl, EGLDisplay display) {
            int[] attributes = {EGL10.EGL_RED_SIZE, red, EGL10.EGL_GREEN_SIZE, green, EGL10.EGL_BLUE_SIZE, blue, EGL10.EGL_ALPHA_SIZE, alpha,
                EGL10.EGL_DEPTH_SIZE, depth, EGL10.EGL_STENCIL_SIZE, stencil, EGL10.EGL_SURFACE_TYPE, EGL10.EGL_WINDOW_BIT,
                EGL10.EGL_RENDERABLE_TYPE, version >= 3 ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_ES2_BIT, EGL10.EGL_NONE};
            EGLConfig[] configs = new EGLConfig[16];
            int[] count = new int[1];
            if (!egl.eglChooseConfig(display, attributes, configs, configs.length, count) || count[0] < 1)
                throw new IllegalArgumentException("No config chosen");
            for (int i = 0; i < count[0] && i < configs.length; i++)
                if (get(egl, display, configs[i], EGL10.EGL_RED_SIZE) == red && get(egl, display, configs[i], EGL10.EGL_GREEN_SIZE) == green
                    && get(egl, display, configs[i], EGL10.EGL_BLUE_SIZE) == blue && get(egl, display, configs[i], EGL10.EGL_ALPHA_SIZE) == alpha)
                    return configs[i];
            return configs[0];
        }
    }

    private Renderer renderer;
    private EGLConfigChooser configChooser;
    private EGLContextFactory contextFactory;
    private EGLWindowSurfaceFactory surfaceFactory;
    private GLWrapper wrapper;
    private int version = 2;
    private int renderMode = RENDERMODE_CONTINUOUSLY;
    private volatile boolean dirty = true;
    private final ArrayList<Runnable> events = new ArrayList<Runnable>();

    private EGL10 egl;
    private EGLDisplay display;
    private EGLConfig config;
    private EGLContext context;
    private EGLSurface eglSurface;
    private GL10 gl;

    public GLSurfaceView(android.content.Context c) { this(c, null); }
    public GLSurfaceView(android.content.Context c, android.util.AttributeSet attrs) { super(c, attrs); getHolder().addCallback(this); }

    private void checkNotStarted() {
        if (renderer != null) throw new IllegalStateException("setRenderer has already been called for this instance.");
    }

    public void setEGLContextClientVersion(int v) { checkNotStarted(); version = v; }
    public void setEGLConfigChooser(EGLConfigChooser chooser) { checkNotStarted(); configChooser = chooser; }
    public void setEGLConfigChooser(boolean needDepth) { setEGLConfigChooser(8, 8, 8, 0, needDepth ? 16 : 0, 0); }
    public void setEGLConfigChooser(int r, int g, int b, int a, int depth, int stencil) { setEGLConfigChooser(new SizeChooser(r, g, b, a, depth, stencil)); }
    public void setEGLContextFactory(EGLContextFactory factory) { checkNotStarted(); contextFactory = factory; }
    public void setEGLWindowSurfaceFactory(EGLWindowSurfaceFactory factory) { checkNotStarted(); surfaceFactory = factory; }
    public void setGLWrapper(GLWrapper w) { wrapper = w; }
    public void setDebugFlags(int flags) {}
    public int getDebugFlags() { return 0; }
    public void setPreserveEGLContextOnPause(boolean b) {}
    public boolean getPreserveEGLContextOnPause() { return false; }
    public void setRenderer(Renderer r) { checkNotStarted(); renderer = r; }
    public void setRenderMode(int m) { renderMode = m; }
    public int getRenderMode() { return renderMode; }
    public void requestRender() { dirty = true; }
    public void onPause() {}
    public void onResume() {}
    public void queueEvent(Runnable r) { synchronized (events) { events.add(r); } }
    public void surfaceCreated(SurfaceHolder holder) {}
    public void surfaceChanged(SurfaceHolder holder, int format, int w, int h) {}
    public void surfaceDestroyed(SurfaceHolder holder) {}
    public void surfaceRedrawNeeded(SurfaceHolder holder) {}

    /* ---- EGL ---- */

    private RuntimeException failure(String what) { return new RuntimeException(what + " failed: EGL error 0x" + Integer.toHexString(egl.eglGetError())); }

    private void startEgl() {
        egl = (EGL10) EGLContext.getEGL();
        display = egl.eglGetDisplay(EGL10.EGL_DEFAULT_DISPLAY);
        if (display == EGL10.EGL_NO_DISPLAY || !egl.eglInitialize(display, new int[2])) throw failure("eglInitialize");
        config = (configChooser != null ? configChooser : new SizeChooser(8, 8, 8, 0, 16, 0)).chooseConfig(egl, display);
        context = contextFactory != null ? contextFactory.createContext(egl, display, config)
            : egl.eglCreateContext(display, config, EGL10.EGL_NO_CONTEXT, new int[] {EGL_CONTEXT_CLIENT_VERSION, version, EGL10.EGL_NONE});
        if (context == null || context == EGL10.EGL_NO_CONTEXT) throw failure("eglCreateContext");
        eglSurface = surfaceFactory != null ? surfaceFactory.createWindowSurface(egl, display, config, getHolder())
                                            : egl.eglCreateWindowSurface(display, config, getHolder(), null);
        if (eglSurface == null || eglSurface == EGL10.EGL_NO_SURFACE) throw failure("eglCreateWindowSurface");
        if (!egl.eglMakeCurrent(display, eglSurface, eglSurface, context)) throw failure("eglMakeCurrent");
        GL raw = context.getGL();
        if (wrapper != null) raw = wrapper.wrap(raw);
        gl = raw instanceof GL10 ? (GL10) raw : null;
    }

    private void stopEgl() {
        if (display == null) return;
        egl.eglMakeCurrent(display, EGL10.EGL_NO_SURFACE, EGL10.EGL_NO_SURFACE, EGL10.EGL_NO_CONTEXT);
        if (eglSurface != null && eglSurface != EGL10.EGL_NO_SURFACE) {
            if (surfaceFactory != null) surfaceFactory.destroySurface(egl, display, eglSurface);
            else egl.eglDestroySurface(display, eglSurface);
        }
        if (context != null && context != EGL10.EGL_NO_CONTEXT) {
            if (contextFactory != null) contextFactory.destroyContext(egl, display, context);
            else egl.eglDestroyContext(display, context);
        }
        display = null;
        eglSurface = null;
        context = null;
    }

    /* ---- host side ---- */

    protected void henge_surfaceCreated() {
        super.henge_surfaceCreated();
        if (renderer == null) return;
        startEgl();
        renderer.onSurfaceCreated(gl, config);
    }
    protected void henge_surfaceChanged(int w, int h) {
        super.henge_surfaceChanged(w, h);
        dirty = true;
        if (renderer != null) renderer.onSurfaceChanged(gl, w, h);
    }
    protected void henge_surfaceDestroyed() {
        stopEgl();
        super.henge_surfaceDestroyed();
    }

    private Runnable nextEvent() { synchronized (events) { return events.isEmpty() ? null : events.remove(0); } }
    protected void henge_drawFrame() {
        if (context == null) return;
        for (Runnable r; (r = nextEvent()) != null; ) r.run();
        if (renderMode == RENDERMODE_WHEN_DIRTY && !dirty) return;
        dirty = false;
        renderer.onDrawFrame(gl);
        egl.eglSwapBuffers(display, eglSurface);
    }
}
