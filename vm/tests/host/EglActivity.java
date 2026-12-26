package dev.henge.hosttest;

import android.opengl.*;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.FloatBuffer;
import javax.microedition.khronos.egl.EGL10;

/**
 * samples/apk-egl: a Java render thread that sets EGL up itself, as engines without GLSurfaceView do. A triangle
 * follows the finger or a controller's left stick; its texture was uploaded on a second, shared context.
 */
public class EglActivity extends android.app.Activity implements SurfaceHolder.Callback, Runnable {
    private static final String VERTEX = "attribute vec2 p; uniform vec2 at; uniform float turn; varying vec2 uv; void main() {"
        + " uv = p + 0.5; gl_Position = vec4(at + mat2(cos(turn), sin(turn), -sin(turn), cos(turn)) * p, 0.0, 1.0); }";
    private static final String FRAGMENT = "precision mediump float; uniform sampler2D t; varying vec2 uv; void main() { gl_FragColor = texture2D(t, uv); }";

    private SurfaceView view;
    private Thread renderer;
    private volatile boolean running;
    private volatile float x, y;

    static void log(String line) { Log.i("egl", line); }
    static void check(String what, boolean ok) { log((ok ? "PASS  " : "FAIL  ") + what + (ok ? "" : " (EGL error " + Integer.toHexString(EGL14.eglGetError()) + ")")); }

    protected void onCreate(android.os.Bundle state) {
        super.onCreate(state);
        view = new SurfaceView(this);
        view.getHolder().addCallback(this);
        setContentView(view);
        listControllers();
    }
    private void listControllers() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d.supportsSource(InputDevice.SOURCE_GAMEPAD)) log("controller " + id + ": " + d.getName());
        }
    }

    public void surfaceCreated(SurfaceHolder h) {
        running = true;
        renderer = new Thread(this, "render");
        renderer.start();
    }
    public void surfaceChanged(SurfaceHolder h, int format, int w, int height) {}
    public void surfaceDestroyed(SurfaceHolder h) {
        running = false;
        try { renderer.join(); } catch (InterruptedException e) {}
        log("render thread ended");
    }

    public void run() {
        EGLDisplay display = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);
        int[] version = new int[2], count = new int[1], value = new int[1];
        check("eglInitialize", display != EGL14.EGL_NO_DISPLAY && EGL14.eglInitialize(display, version, 0, version, 1) && version[0] == 1);
        int[] wanted = {EGL14.EGL_RED_SIZE, 8, EGL14.EGL_GREEN_SIZE, 8, EGL14.EGL_BLUE_SIZE, 8, EGL14.EGL_DEPTH_SIZE, 16,
            EGL14.EGL_RENDERABLE_TYPE, EGL14.EGL_OPENGL_ES2_BIT, EGL14.EGL_NONE};
        EGLConfig[] configs = new EGLConfig[8];
        check("eglChooseConfig", EGL14.eglChooseConfig(display, wanted, 0, configs, 0, configs.length, count, 0) && count[0] > 0 && configs[0] != null);
        check("eglGetConfigAttrib", EGL14.eglGetConfigAttrib(display, configs[0], EGL14.EGL_DEPTH_SIZE, value, 0) && value[0] >= 16);
        boolean thrown = false;
        try { EGL14.eglChooseConfig(display, new int[] {EGL14.EGL_RED_SIZE, 8}, 0, configs, 0, 1, count, 0); } catch (IllegalArgumentException e) { thrown = true; }
        check("an attribute list needs EGL_NONE", thrown);

        int[] contextAttributes = {EGL14.EGL_CONTEXT_CLIENT_VERSION, 2, EGL14.EGL_NONE};
        EGLContext context = EGL14.eglCreateContext(display, configs[0], EGL14.EGL_NO_CONTEXT, contextAttributes, 0);
        check("eglCreateContext", context != null && !context.equals(EGL14.EGL_NO_CONTEXT));
        EGLSurface surface = EGL14.eglCreateWindowSurface(display, configs[0], view.getHolder(), new int[] {EGL14.EGL_NONE}, 0);
        check("eglCreateWindowSurface", surface != null && !surface.equals(EGL14.EGL_NO_SURFACE));
        int texture = loadShared(display, configs[0], context, contextAttributes);
        check("eglMakeCurrent", EGL14.eglMakeCurrent(display, surface, surface, context) && context.equals(EGL14.eglGetCurrentContext())
            && surface.equals(EGL14.eglGetCurrentSurface(EGL14.EGL_DRAW)));
        int[] size = new int[2];
        EGL14.eglQuerySurface(display, surface, EGL14.EGL_WIDTH, size, 0);
        EGL14.eglQuerySurface(display, surface, EGL14.EGL_HEIGHT, size, 1);
        check("eglQuerySurface", size[0] == view.getWidth() && size[1] == view.getHeight());
        // the older API sees the same state
        EGL10 egl = (EGL10) javax.microedition.khronos.egl.EGLContext.getEGL();
        check("EGL10", egl.eglGetCurrentContext() != EGL10.EGL_NO_CONTEXT && egl.eglQueryString(egl.eglGetCurrentDisplay(), EGL10.EGL_VERSION) != null);

        int frames = draw(display, surface, texture, size);
        check("drew frames", frames > 0);
        EGL14.eglMakeCurrent(display, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT);
        check("nothing is current", EGL14.EGL_NO_CONTEXT.equals(EGL14.eglGetCurrentContext()));
        check("destroyed", EGL14.eglDestroySurface(display, surface) && EGL14.eglDestroyContext(display, context) && EGL14.eglReleaseThread() && EGL14.eglTerminate(display));
    }

    /** Uploads a texture on another thread, with a context that shares with the renderer's. */
    private static int loadShared(final EGLDisplay display, final EGLConfig config, final EGLContext share, final int[] contextAttributes) {
        final int[] texture = new int[1];
        Thread loader = new Thread("loader") { public void run() {
            EGLContext context = EGL14.eglCreateContext(display, config, share, contextAttributes, 0);
            EGLSurface small = EGL14.eglCreatePbufferSurface(display, config, new int[] {EGL14.EGL_WIDTH, 1, EGL14.EGL_HEIGHT, 1, EGL14.EGL_NONE}, 0);
            check("shared context on a pbuffer", EGL14.eglMakeCurrent(display, small, small, context));
            android.graphics.Bitmap b = android.graphics.Bitmap.createBitmap(64, 64, android.graphics.Bitmap.Config.ARGB_8888);
            android.graphics.Canvas c = new android.graphics.Canvas(b);
            android.graphics.Paint p = new android.graphics.Paint();
            p.setShader(new android.graphics.LinearGradient(0, 0, 64, 64, 0xffff8000, 0xff00a0ff, android.graphics.Shader.TileMode.CLAMP));
            c.drawPaint(p);
            GLES20.glGenTextures(1, texture, 0);
            GLES20.glBindTexture(GLES20.GL_TEXTURE_2D, texture[0]);
            GLES20.glTexParameteri(GLES20.GL_TEXTURE_2D, GLES20.GL_TEXTURE_MIN_FILTER, GLES20.GL_LINEAR);
            GLUtils.texImage2D(GLES20.GL_TEXTURE_2D, 0, b, 0);
            GLES20.glFinish();
            EGL14.eglMakeCurrent(display, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT);
            EGL14.eglDestroySurface(display, small);
            EGL14.eglDestroyContext(display, context);
        } };
        loader.start();
        try { loader.join(); } catch (InterruptedException e) {}
        return texture[0];
    }

    private static int shader(int type, String source) {
        int s = GLES20.glCreateShader(type);
        GLES20.glShaderSource(s, source);
        GLES20.glCompileShader(s);
        return s;
    }

    private int draw(EGLDisplay display, EGLSurface surface, int texture, int[] size) {
        int program = GLES20.glCreateProgram();
        GLES20.glAttachShader(program, shader(GLES20.GL_VERTEX_SHADER, VERTEX));
        GLES20.glAttachShader(program, shader(GLES20.GL_FRAGMENT_SHADER, FRAGMENT));
        GLES20.glLinkProgram(program);
        int position = GLES20.glGetAttribLocation(program, "p"), at = GLES20.glGetUniformLocation(program, "at"), turn = GLES20.glGetUniformLocation(program, "turn");
        FloatBuffer points = ByteBuffer.allocateDirect(24).order(ByteOrder.nativeOrder()).asFloatBuffer();
        points.put(new float[] {-0.4f, -0.3f, 0.4f, -0.3f, 0, 0.45f}).position(0);
        GLES20.glViewport(0, 0, size[0], size[1]);
        int frames = 0;
        for (; running && EGL14.eglSwapBuffers(display, surface); frames++) {
            GLES20.glClearColor(0.1f, 0.1f, 0.16f, 1);
            GLES20.glClear(GLES20.GL_COLOR_BUFFER_BIT);
            GLES20.glUseProgram(program);
            GLES20.glBindTexture(GLES20.GL_TEXTURE_2D, texture);
            GLES20.glUniform2f(at, x, y);
            GLES20.glUniform1f(turn, frames * 0.02f);
            GLES20.glEnableVertexAttribArray(position);
            GLES20.glVertexAttribPointer(position, 2, GLES20.GL_FLOAT, false, 0, points);
            GLES20.glDrawArrays(GLES20.GL_TRIANGLES, 0, 3);
            if (frames == 1) log("drawing");
        }
        return frames;
    }

    public boolean onTouchEvent(MotionEvent e) {
        x = e.getX() / view.getWidth() * 2 - 1;
        y = 1 - e.getY() / view.getHeight() * 2;
        return true;
    }
    public boolean onGenericMotionEvent(MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK)) return false;
        x = e.getAxisValue(MotionEvent.AXIS_X);
        y = -e.getAxisValue(MotionEvent.AXIS_Y);
        log("stick " + e.getDeviceId() + " " + x + "," + y + " right " + e.getAxisValue(MotionEvent.AXIS_Z) + "," + e.getAxisValue(MotionEvent.AXIS_RZ)
            + " triggers " + e.getAxisValue(MotionEvent.AXIS_LTRIGGER) + "," + e.getAxisValue(MotionEvent.AXIS_GAS)
            + " hat " + e.getAxisValue(MotionEvent.AXIS_HAT_X) + "," + e.getAxisValue(MotionEvent.AXIS_HAT_Y));
        return x != 1; // full right is left to the framework: an arrow key
    }
    public boolean onKeyDown(int code, KeyEvent e) {
        log("down " + KeyEvent.keyCodeToString(code) + " device " + e.getDeviceId() + (KeyEvent.isGamepadButton(code) ? " button" : ""));
        return code == KeyEvent.KEYCODE_BUTTON_X || super.onKeyDown(code, e);
    }
    public boolean onKeyUp(int code, KeyEvent e) {
        log("up " + KeyEvent.keyCodeToString(code));
        return super.onKeyUp(code, e);
    }
}
