package android.view;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;

public class View {
    public interface OnTouchListener { boolean onTouch(View v, MotionEvent e); }
    public interface OnKeyListener { boolean onKey(View v, int keyCode, KeyEvent e); }
    public interface OnClickListener { void onClick(View v); }

    public static final int VISIBLE = 0, INVISIBLE = 4, GONE = 8, NO_ID = -1;
    public static final int SYSTEM_UI_FLAG_LOW_PROFILE = 1, SYSTEM_UI_FLAG_HIDE_NAVIGATION = 2, SYSTEM_UI_FLAG_FULLSCREEN = 4,
        SYSTEM_UI_FLAG_LAYOUT_STABLE = 0x100, SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION = 0x200,
        SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN = 0x400, SYSTEM_UI_FLAG_IMMERSIVE = 0x800, SYSTEM_UI_FLAG_IMMERSIVE_STICKY = 0x1000;

    private final Context context;
    private OnTouchListener touchListener;
    private OnKeyListener keyListener;
    private OnClickListener clickListener;
    private ViewGroup.LayoutParams params;
    private Object tag;
    private int id = NO_ID, visibility = VISIBLE;
    ViewGroup parent;
    int width, height;

    public View() { this(null); }
    public View(Context c) { context = c; }
    public View(Context c, android.util.AttributeSet attrs) { this(c); }

    public final Context getContext() { return context; }
    public final int getWidth() { return width; }
    public final int getHeight() { return height; }
    public int getId() { return id; }
    public void setId(int i) { id = i; }
    public Object getTag() { return tag; }
    public void setTag(Object o) { tag = o; }
    public View findViewById(int i) { return i != NO_ID && i == id ? this : null; }
    public final ViewGroup getParent() { return parent; }
    public ViewGroup.LayoutParams getLayoutParams() { return params; }
    public void setLayoutParams(ViewGroup.LayoutParams p) { params = p; }
    public int getVisibility() { return visibility; }
    public void setVisibility(int v) { visibility = v; }
    public void setSystemUiVisibility(int flags) {}
    public void setKeepScreenOn(boolean on) {}
    public void setFocusable(boolean on) {}
    public void setFocusableInTouchMode(boolean on) {}
    public final boolean requestFocus() { return true; }
    public void invalidate() {}
    public void postInvalidate() {}
    public void requestLayout() {}
    protected void onSizeChanged(int w, int h, int oldW, int oldH) {}

    public void setOnTouchListener(OnTouchListener l) { touchListener = l; }
    public void setOnKeyListener(OnKeyListener l) { keyListener = l; }
    public void setOnClickListener(OnClickListener l) { clickListener = l; }
    public boolean onTouchEvent(MotionEvent e) {
        if (clickListener == null) return false;
        if (e.getActionMasked() == MotionEvent.ACTION_UP) performClick();
        return true;
    }
    public boolean performClick() {
        if (clickListener == null) return false;
        clickListener.onClick(this);
        return true;
    }
    public boolean onKeyDown(int keyCode, KeyEvent e) { return false; }
    public boolean onKeyUp(int keyCode, KeyEvent e) { return false; }

    public boolean dispatchTouchEvent(MotionEvent e) {
        if (touchListener != null && touchListener.onTouch(this, e)) return true;
        return onTouchEvent(e);
    }
    /** Focus is not tracked: every visible view is offered each key. */
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (keyListener != null && keyListener.onKey(this, e.getKeyCode(), e)) return true;
        return e.getAction() == KeyEvent.ACTION_DOWN ? onKeyDown(e.getKeyCode(), e) : onKeyUp(e.getKeyCode(), e);
    }

    public boolean post(Runnable r) { return postDelayed(r, 0); }
    public boolean postDelayed(Runnable r, long delay) { return new Handler(Looper.getMainLooper()).postDelayed(r, delay); }

    // host side
    /** Gives this view and everything in it the window's size. */
    public void henge_layout(int w, int h) {
        int oldW = width, oldH = height;
        width = w;
        height = h;
        if (w != oldW || h != oldH) onSizeChanged(w, h, oldW, oldH);
    }
    /** The first SurfaceView in this subtree, or null. */
    public SurfaceView henge_surfaceView() { return null; }
}
