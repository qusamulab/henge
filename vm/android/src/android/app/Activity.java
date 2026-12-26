package android.app;

import android.content.ContextWrapper;
import android.content.res.Resources;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewRoot;
import android.view.Window;
import android.view.WindowManager;

public class Activity extends ContextWrapper implements KeyEvent.Callback {
    public volatile boolean henge_finished; // the host polls it
    private int trackedKey = -1; // the last key-down's startTracking()
    private long keyDownTime;
    private final Window window = new Window(this);
    private final ViewRoot root = window.henge_root();
    private final int[] directionX = new int[InputDevice.HENGE_MAX_ID + 1], directionY = new int[InputDevice.HENGE_MAX_ID + 1]; // arrow keys held, by device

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
    public boolean onGenericMotionEvent(MotionEvent e) { return false; }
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

    public boolean dispatchTouchEvent(MotionEvent e) { return root.decor.dispatchTouchEvent(e) || onTouchEvent(e); }
    public boolean dispatchGenericMotionEvent(MotionEvent e) { return root.decor.dispatchGenericMotionEvent(e) || onGenericMotionEvent(e); }
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (root.decor.dispatchKeyEvent(e)) return true;
        return e.getAction() == KeyEvent.ACTION_DOWN ? onKeyDown(e.getKeyCode(), e) : onKeyUp(e.getKeyCode(), e);
    }

    public void setContentView(View v) { setContentView(v, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)); }
    public void setContentView(View v, ViewGroup.LayoutParams p) {
        root.decor.removeAllViews();
        root.decor.addView(v, p);
    }
    public void setContentView(int layout) { throw new Resources.NotFoundException("henge does not read layout resources (#0x" + Integer.toHexString(layout) + ")"); }
    public void addContentView(View v, ViewGroup.LayoutParams p) { root.decor.addView(v, p); }
    public <T extends View> T findViewById(int id) { return root.decor.findViewById(id); }
    public View getCurrentFocus() { return null; }
    public WindowManager getWindowManager() { return window.getWindowManager(); }
    public Window getWindow() { return window; }
    public final boolean requestWindowFeature(int f) { return true; }
    public void setRequestedOrientation(int o) {}
    public int getRequestedOrientation() { return -1; }
    public void setTitle(CharSequence title) {}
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
    public final void henge_focus(boolean f) { onWindowFocusChanged(f); root.decor.dispatchWindowFocusChanged(f); }
    public final void henge_resize(int w, int h, float density) {
        Resources.getSystem().henge_setDisplay(w, h, density);
        root.resize(w, h);
    }
    public final void henge_update() { root.update(); }
    public final void henge_drawFrame() { root.drawFrame(); }
    public final void henge_draw() { root.draw(); }
    public final void henge_destroySurface() { root.destroySurface(); }

    public final void henge_key(int action, int code, int meta, int device, int source) {
        long now = SystemClock.uptimeMillis();
        if (action == KeyEvent.ACTION_DOWN) keyDownTime = now;
        KeyEvent e = new KeyEvent(keyDownTime, now, action, code, 0, meta, device, 0, 0, source);
        if (action == KeyEvent.ACTION_UP && trackedKey == code) e.startTracking();
        boolean handled = dispatchKeyEvent(e);
        if (action == KeyEvent.ACTION_DOWN) trackedKey = e.isTracking() ? code : -1;
        else if (trackedKey == code) trackedKey = -1;
        if (handled) return;
        // Android's key maps give these another meaning when the app leaves them alone
        if (code == KeyEvent.KEYCODE_ESCAPE || code == KeyEvent.KEYCODE_BUTTON_B) henge_key(action, KeyEvent.KEYCODE_BACK, meta, device, source);
        else if (code == KeyEvent.KEYCODE_BUTTON_A) henge_key(action, KeyEvent.KEYCODE_DPAD_CENTER, meta, device, source);
    }
    /** All axes of a controller after one changed. Unless the app handles them, the D-pad and left stick act as arrow keys. */
    public final void henge_joystick(int device, float lx, float ly, float rx, float ry, float lt, float rt, float hatX, float hatY) {
        boolean handled = dispatchGenericMotionEvent(MotionEvent.henge_joystick(device, SystemClock.uptimeMillis(), lx, ly, rx, ry, lt, rt, hatX, hatY));
        direction(directionX, device, handled ? 0 : sign(hatX != 0 ? hatX : lx), KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT);
        direction(directionY, device, handled ? 0 : sign(hatY != 0 ? hatY : ly), KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN);
    }
    private static int sign(float v) { return v <= -0.5f ? -1 : v >= 0.5f ? 1 : 0; }
    private void direction(int[] held, int device, int now, int negative, int positive) {
        int before = held[device];
        if (now == before) return;
        held[device] = now;
        if (before != 0) henge_key(KeyEvent.ACTION_UP, before < 0 ? negative : positive, 0, device, InputDevice.SOURCE_KEYBOARD);
        if (now != 0) henge_key(KeyEvent.ACTION_DOWN, now < 0 ? negative : positive, 0, device, InputDevice.SOURCE_KEYBOARD);
    }
}
