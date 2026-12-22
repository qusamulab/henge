package dev.henge.surface;

import android.util.Log;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.FrameLayout;

/** samples/apk-surface: a Java thread runs the native render loop (samples/libsurface) on the SurfaceView. */
public class SurfaceActivity extends android.app.Activity implements SurfaceHolder.Callback, Runnable {
    private Surface surface;
    private SurfaceView view;
    private Thread renderer;

    /** Creates EGL on the surface and draws until stopRendering; returns the frames shown, or a negative step that failed. */
    private static native int render(Surface surface);
    private static native void stopRendering();
    /** How red the frames are, 0 to 1. */
    private static native void setLevel(float level);

    protected void onCreate(android.os.Bundle state) {
        System.loadLibrary("surface");
        view = new SurfaceView(this);
        view.getHolder().addCallback(this);
        FrameLayout frame = new FrameLayout(this);
        frame.addView(view);
        setContentView(frame);
    }
    public void surfaceCreated(SurfaceHolder h) {
        surface = h.getSurface();
        renderer = new Thread(this, "render");
        renderer.start();
    }
    public void surfaceChanged(SurfaceHolder h, int format, int w, int height) { Log.i("surface", "changed " + w + "x" + height); }
    public void surfaceDestroyed(SurfaceHolder h) {
        stopRendering();
        try { renderer.join(); } catch (InterruptedException e) {}
    }
    public void run() {
        int frames = render(surface);
        Log.i("surface", (frames > 0 ? "PASS" : "FAIL") + ": native EGL on a SurfaceView (" + (frames > 0 ? "drew frames" : "step " + frames) + ")");
    }
    public boolean onTouchEvent(MotionEvent e) { setLevel(e.getX() / view.getWidth()); return true; }
    public boolean onKeyDown(int code, KeyEvent e) {
        Log.i("surface", "key " + code + " '" + (e.isPrintingKey() ? String.valueOf((char) e.getUnicodeChar()) : "") + "'");
        return super.onKeyDown(code, e);
    }
    public void onBackPressed() { Log.i("surface", "Back"); super.onBackPressed(); }
}
