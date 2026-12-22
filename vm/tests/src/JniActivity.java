package dev.henge.jnitest;

import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.FrameLayout;

/** Runs the JNI tests, then logs its surface, keys and touches for tests/test_vm_jni_host.c. */
public class JniActivity extends android.app.Activity implements SurfaceHolder.Callback {
    private static native int runNative();
    /** The width of the ANativeWindow behind s, or -1 if it has none. */
    private static native int windowWidth(Surface s);
    private Surface surface;

    private static void log(String line) { android.util.Log.i("JniActivity", line); }
    protected void onCreate(android.os.Bundle state) {
        super.onCreate(state);
        System.loadLibrary("jnitest");
        int result = runNative();
        if (result != 0) throw new IllegalStateException("JNI test failed: " + result);
        log("PASS: Java Activity through JNI");
        SurfaceView view = new SurfaceView(this);
        view.getHolder().addCallback(this);
        surface = view.getHolder().getSurface();
        FrameLayout frame = new FrameLayout(this);
        frame.addView(view);
        frame.addView(new android.view.View(this) {
            public boolean onTouchEvent(MotionEvent e) { return e.getX() < 100 && e.getActionMasked() == 0; }
            public boolean dispatchTouchEvent(MotionEvent e) {
                boolean mine = super.dispatchTouchEvent(e);
                log("child touch " + e.getAction() + " " + mine);
                return mine;
            }
        });
        setContentView(frame);
        log("before: " + windowWidth(surface) + " " + windowWidth(null));
    }
    public void surfaceCreated(SurfaceHolder h) { log("created " + h.isCreating() + " " + windowWidth(h.getSurface())); }
    public void surfaceChanged(SurfaceHolder h, int format, int w, int height) { log("changed " + w + "x" + height + " " + windowWidth(h.getSurface())); }
    public void surfaceDestroyed(SurfaceHolder h) { log("destroyed " + windowWidth(h.getSurface())); }
    protected void onPause() { log("onPause"); }
    protected void onStop() { log("onStop " + windowWidth(surface)); }
    public boolean onTouchEvent(MotionEvent e) { log("activity touch " + e.getAction()); return true; }
    public boolean onKeyDown(int code, KeyEvent e) {
        log("down " + code + " " + e.getUnicodeChar() + " " + Integer.toHexString(e.getMetaState()));
        return super.onKeyDown(code, e);
    }
    public boolean onKeyUp(int code, KeyEvent e) { log("up " + code); return super.onKeyUp(code, e); }
    private boolean asked;
    public void onBackPressed() { log("back"); if (asked) super.onBackPressed(); asked = true; }
}
