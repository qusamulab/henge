package dev.henge.hosttest;

import android.opengl.GLSurfaceView;
import android.os.Handler;
import android.util.Log;
import android.view.MotionEvent;

/** Logs every callback the host makes; tests/test_vm_host.c compares the log with the expected sequence. */
public class HostActivity extends android.app.Activity implements GLSurfaceView.Renderer {
    private boolean drawn, fail;

    static void log(String line) { Log.i("host", line); }

    protected void onCreate(android.os.Bundle state) {
        log("onCreate");
        GLSurfaceView view = new GLSurfaceView(this) {
            public boolean onTouchEvent(MotionEvent e) { touch(e); return true; }
        };
        view.setEGLContextClientVersion(3);
        view.setRenderer(this);
        setContentView(view);
        new Handler().post(new Runnable() { public void run() { log("posted"); } });
    }
    protected void onStart() { log("onStart"); }
    protected void onResume() { log("onResume"); }
    protected void onPause() { log("onPause"); }
    protected void onStop() { log("onStop"); }
    protected void onDestroy() { log("onDestroy"); }
    public void onWindowFocusChanged(boolean focus) { log("focus " + focus); }

    void touch(MotionEvent e) {
        String line = "touch " + e.getActionMasked() + "@" + e.getActionIndex();
        for (int i = 0; i < e.getPointerCount(); i++)
            line += " " + e.getPointerId(i) + ":" + (int) e.getX(i) + "," + (int) e.getY(i);
        log(line);
        if (e.getPointerId(0) == 99) fail = true;
    }

    public void onSurfaceCreated(javax.microedition.khronos.opengles.GL10 gl, javax.microedition.khronos.egl.EGLConfig config) { log("surfaceCreated"); }
    public void onSurfaceChanged(javax.microedition.khronos.opengles.GL10 gl, int w, int h) { log("surfaceChanged " + w + "x" + h); }
    public void onDrawFrame(javax.microedition.khronos.opengles.GL10 gl) {
        if (fail) throw new IllegalStateException("draw");
        if (!drawn) log("draw");
        drawn = true;
    }
}
