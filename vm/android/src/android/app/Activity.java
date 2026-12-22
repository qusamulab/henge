package android.app;

import android.content.ContextWrapper;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.FrameLayout;

public class Activity extends ContextWrapper implements KeyEvent.Callback {
    private View contentView;
    public volatile boolean henge_finished; // the host polls it
    private int trackedKey = -1; // the last key-down's startTracking()
    private long keyDownTime;
    private final Window window = new Window();

    public Activity() {}

    protected void onCreate(Bundle savedInstanceState) {}
    protected void onStart() {}
    protected void onResume() {}
    protected void onPause() {}
    protected void onStop() {}
    protected void onDestroy() {}
    protected void onRestart() {}
    public void onWindowFocusChanged(boolean hasFocus) {}
    public boolean onTouchEvent(MotionEvent e) { return false; }
    public boolean onKeyDown(int keyCode, KeyEvent e) {
        if (keyCode != KeyEvent.KEYCODE_BACK) return false;
        e.startTracking();
        return true;
    }
    public boolean onKeyUp(int keyCode, KeyEvent e) {
        if (keyCode != KeyEvent.KEYCODE_BACK || !e.isTracking() || e.isCanceled()) return false;
        onBackPressed();
        return true;
    }
    public void onBackPressed() { finish(); }

    public boolean dispatchTouchEvent(MotionEvent e) {
        return contentView != null && contentView.dispatchTouchEvent(e) || onTouchEvent(e);
    }
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (contentView != null && contentView.dispatchKeyEvent(e)) return true;
        return e.getAction() == KeyEvent.ACTION_DOWN ? onKeyDown(e.getKeyCode(), e) : onKeyUp(e.getKeyCode(), e);
    }

    public void setContentView(View v) { contentView = v; }
    public void setContentView(View v, ViewGroup.LayoutParams p) { v.setLayoutParams(p); setContentView(v); }
    public void addContentView(View v, ViewGroup.LayoutParams p) {
        if (contentView == null) { setContentView(v, p); return; }
        FrameLayout both = new FrameLayout(this);
        both.addView(contentView);
        both.addView(v, p);
        setContentView(both);
    }
    public View findViewById(int id) { return contentView == null ? null : contentView.findViewById(id); }
    public Window getWindow() { return window; }
    public boolean requestWindowFeature(int f) { return true; }
    public void setRequestedOrientation(int o) {}
    public void finish() { henge_finished = true; }
    public boolean isFinishing() { return henge_finished; }
    public final void runOnUiThread(Runnable r) {
        if (Looper.getMainLooper().isCurrentThread()) r.run();
        else new Handler(Looper.getMainLooper()).post(r);
    }
    public final Activity getParent() { return null; }

    // called by the host
    public final void henge_create(Bundle b) { onCreate(b); }
    public final void henge_start() { onStart(); }
    public final void henge_resume() { onResume(); }
    public final void henge_pause() { onPause(); }
    public final void henge_stop() { onStop(); }
    public final void henge_destroy() { onDestroy(); }
    public final void henge_focus(boolean f) { onWindowFocusChanged(f); }
    public final SurfaceView henge_surfaceView() { return contentView == null ? null : contentView.henge_surfaceView(); }
    public final void henge_layout(int w, int h) { if (contentView != null) contentView.henge_layout(w, h); }
    public final void henge_key(int action, int code, int meta) {
        long now = SystemClock.uptimeMillis();
        if (action == KeyEvent.ACTION_DOWN) keyDownTime = now;
        KeyEvent e = new KeyEvent(keyDownTime, now, action, code, 0, meta);
        if (action == KeyEvent.ACTION_UP && trackedKey == code) e.startTracking();
        boolean handled = dispatchKeyEvent(e);
        if (action == KeyEvent.ACTION_DOWN) trackedKey = e.isTracking() ? code : -1;
        else if (trackedKey == code) trackedKey = -1;
        // Android's keyboard maps an unhandled Escape to Back
        if (!handled && code == KeyEvent.KEYCODE_ESCAPE) henge_key(action, KeyEvent.KEYCODE_BACK, meta);
    }
}
