package android.view;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.os.Handler;
import android.os.Looper;

public class View {
    public interface OnTouchListener { boolean onTouch(View v, MotionEvent e); }
    public interface OnKeyListener { boolean onKey(View v, int keyCode, KeyEvent e); }
    public interface OnGenericMotionListener { boolean onGenericMotion(View v, MotionEvent e); }
    public interface OnClickListener { void onClick(View v); }

    /** A size in the low 30 bits and what it means in the top two. */
    public static class MeasureSpec {
        public static final int UNSPECIFIED = 0, EXACTLY = 1 << 30, AT_MOST = 2 << 30;
        private static final int MODE_MASK = 3 << 30;

        public static int makeMeasureSpec(int size, int mode) { return size & ~MODE_MASK | mode & MODE_MASK; }
        public static int getMode(int spec) { return spec & MODE_MASK; }
        public static int getSize(int spec) { return spec & ~MODE_MASK; }
    }

    public static final int VISIBLE = 0, INVISIBLE = 4, GONE = 8, NO_ID = -1;
    public static final int MEASURED_SIZE_MASK = 0xffffff, MEASURED_STATE_MASK = 0xff000000;
    public static final int LAYER_TYPE_NONE = 0, LAYER_TYPE_SOFTWARE = 1, LAYER_TYPE_HARDWARE = 2;
    public static final int SYSTEM_UI_FLAG_LOW_PROFILE = 1, SYSTEM_UI_FLAG_HIDE_NAVIGATION = 2, SYSTEM_UI_FLAG_FULLSCREEN = 4,
        SYSTEM_UI_FLAG_LAYOUT_STABLE = 0x100, SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION = 0x200,
        SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN = 0x400, SYSTEM_UI_FLAG_IMMERSIVE = 0x800, SYSTEM_UI_FLAG_IMMERSIVE_STICKY = 0x1000;

    private final Context context;
    private OnTouchListener touchListener;
    private OnKeyListener keyListener;
    private OnGenericMotionListener motionListener;
    private OnClickListener clickListener;
    private ViewGroup.LayoutParams params;
    private Object tag;
    private int id = NO_ID, visibility = VISIBLE;
    private int left, top, right, bottom, measuredWidth, measuredHeight, minWidth, minHeight, scrollX, scrollY;
    private int paddingLeft, paddingTop, paddingRight, paddingBottom;
    private float alpha = 1, translationX, translationY;
    private Drawable background;
    private boolean attached, enabled = true, clickable, focusable, pressed, willNotDraw;
    ViewGroup parent;

    public View() { this(null); }
    public View(Context c) { context = c; }
    public View(Context c, android.util.AttributeSet attrs) { this(c); }
    public View(Context c, android.util.AttributeSet attrs, int style) { this(c); }

    public final Context getContext() { return context; }
    public android.content.res.Resources getResources() { return android.content.res.Resources.getSystem(); }
    public int getId() { return id; }
    public void setId(int i) { id = i; }
    public Object getTag() { return tag; }
    public void setTag(Object o) { tag = o; }
    public final <T extends View> T findViewById(int i) { return i == NO_ID ? null : (T) henge_find(i); }
    View henge_find(int i) { return i == id ? this : null; }
    public final ViewParent getParent() { return parent; }
    public View getRootView() { View v = this; while (v.parent != null) v = v.parent; return v; }
    public int getVisibility() { return visibility; }
    public void setVisibility(int v) { if (v != visibility) { visibility = v; requestLayout(); } }
    public boolean isShown() {
        for (View v = this; v != null; v = v.parent) if (v.visibility != VISIBLE) return false;
        return true;
    }
    public boolean isEnabled() { return enabled; }
    public void setEnabled(boolean on) { enabled = on; invalidate(); }
    public boolean isClickable() { return clickable; }
    public void setClickable(boolean on) { clickable = on; }
    public boolean isPressed() { return pressed; }
    public void setPressed(boolean on) { if (on != pressed) { pressed = on; invalidate(); } }
    public void setSystemUiVisibility(int flags) {}
    public int getSystemUiVisibility() { return 0; }
    public void setKeepScreenOn(boolean on) {}
    public void setLayerType(int type, android.graphics.Paint p) {}
    public void setContentDescription(CharSequence text) {}
    public void setFocusable(boolean on) { focusable = on; }
    public final boolean isFocusable() { return focusable; }
    public void setFocusableInTouchMode(boolean on) { if (on) focusable = true; }
    public final boolean requestFocus() { return true; }
    public boolean isFocused() { return false; }
    public boolean isInTouchMode() { return true; }

    /* ---- window ---- */

    protected void onAttachedToWindow() {}
    protected void onDetachedFromWindow() {}
    public void onWindowFocusChanged(boolean hasFocus) {}
    public void dispatchWindowFocusChanged(boolean hasFocus) { onWindowFocusChanged(hasFocus); }
    public boolean isAttachedToWindow() { return attached; }
    void henge_setAttached(boolean on) {
        if (attached == on) return;
        attached = on;
        if (on) onAttachedToWindow(); else onDetachedFromWindow();
    }
    public boolean post(Runnable r) { return postDelayed(r, 0); }
    public boolean postDelayed(Runnable r, long delay) { return new Handler(Looper.getMainLooper()).postDelayed(r, delay); }
    public boolean removeCallbacks(Runnable r) { Looper.getMainLooper().henge_removeCallbacks(r); return true; }
    public void postOnAnimation(Runnable r) { postDelayed(r, 16); }
    public Handler getHandler() { return new Handler(Looper.getMainLooper()); }

    /* ---- measuring and layout ---- */

    public ViewGroup.LayoutParams getLayoutParams() { return params; }
    public void setLayoutParams(ViewGroup.LayoutParams p) { params = p; requestLayout(); }
    public void requestLayout() { ViewRoot.requestLayout(); }
    public final int getLeft() { return left; }
    public final int getTop() { return top; }
    public final int getRight() { return right; }
    public final int getBottom() { return bottom; }
    public final int getWidth() { return right - left; }
    public final int getHeight() { return bottom - top; }
    public final int getMeasuredWidth() { return measuredWidth; }
    public final int getMeasuredHeight() { return measuredHeight; }
    public int getPaddingLeft() { return paddingLeft; }
    public int getPaddingTop() { return paddingTop; }
    public int getPaddingRight() { return paddingRight; }
    public int getPaddingBottom() { return paddingBottom; }
    public int getPaddingStart() { return paddingLeft; }
    public int getPaddingEnd() { return paddingRight; }
    public void setPadding(int l, int t, int r, int b) { paddingLeft = l; paddingTop = t; paddingRight = r; paddingBottom = b; requestLayout(); }
    public void setPaddingRelative(int start, int t, int end, int b) { setPadding(start, t, end, b); }
    public void setMinimumWidth(int w) { minWidth = w; requestLayout(); }
    public void setMinimumHeight(int h) { minHeight = h; requestLayout(); }
    public int getMinimumWidth() { return minWidth; }
    public int getMinimumHeight() { return minHeight; }
    protected int getSuggestedMinimumWidth() { return background == null ? minWidth : Math.max(minWidth, background.getMinimumWidth()); }
    protected int getSuggestedMinimumHeight() { return background == null ? minHeight : Math.max(minHeight, background.getMinimumHeight()); }

    public static int getDefaultSize(int size, int spec) { return MeasureSpec.getMode(spec) == MeasureSpec.UNSPECIFIED ? size : MeasureSpec.getSize(spec); }
    public static int resolveSize(int size, int spec) {
        int mode = MeasureSpec.getMode(spec), limit = MeasureSpec.getSize(spec);
        return mode == MeasureSpec.EXACTLY ? limit : mode == MeasureSpec.AT_MOST ? Math.min(size, limit) : size;
    }
    public static int resolveSizeAndState(int size, int spec, int childState) { return resolveSize(size, spec); }

    public final void measure(int widthSpec, int heightSpec) {
        measuredWidth = -1;
        onMeasure(widthSpec, heightSpec);
        if (measuredWidth < 0) throw new IllegalStateException(getClass().getName() + "#onMeasure() did not set the measured dimension by calling setMeasuredDimension()");
    }
    protected void onMeasure(int widthSpec, int heightSpec) {
        setMeasuredDimension(getDefaultSize(getSuggestedMinimumWidth(), widthSpec), getDefaultSize(getSuggestedMinimumHeight(), heightSpec));
    }
    protected final void setMeasuredDimension(int w, int h) { measuredWidth = w & MEASURED_SIZE_MASK; measuredHeight = h & MEASURED_SIZE_MASK; }

    public void layout(int l, int t, int r, int b) {
        int oldWidth = getWidth(), oldHeight = getHeight();
        boolean changed = l != left || t != top || r != right || b != bottom;
        left = l; top = t; right = r; bottom = b;
        if (getWidth() != oldWidth || getHeight() != oldHeight) onSizeChanged(getWidth(), getHeight(), oldWidth, oldHeight);
        onLayout(changed, l, t, r, b);
    }
    protected void onLayout(boolean changed, int l, int t, int r, int b) {}
    protected void onSizeChanged(int w, int h, int oldW, int oldH) {}

    public float getX() { return left + translationX; }
    public float getY() { return top + translationY; }
    public void setX(float x) { setTranslationX(x - left); }
    public void setY(float y) { setTranslationY(y - top); }
    public float getTranslationX() { return translationX; }
    public float getTranslationY() { return translationY; }
    public void setTranslationX(float x) { translationX = x; invalidate(); }
    public void setTranslationY(float y) { translationY = y; invalidate(); }
    public final int getScrollX() { return scrollX; }
    public final int getScrollY() { return scrollY; }
    public void scrollTo(int x, int y) {
        if (x == scrollX && y == scrollY) return;
        int oldX = scrollX, oldY = scrollY;
        scrollX = x;
        scrollY = y;
        onScrollChanged(x, y, oldX, oldY);
        invalidate();
    }
    public void scrollBy(int dx, int dy) { scrollTo(scrollX + dx, scrollY + dy); }
    protected void onScrollChanged(int l, int t, int oldL, int oldT) {}
    /** The window fills the screen. */
    public void getLocationOnScreen(int[] out) { getLocationInWindow(out); }
    public void getLocationInWindow(int[] out) {
        float x = 0, y = 0;
        for (View v = this; v != null; v = v.parent) {
            x += v.getX() - (v == this ? 0 : v.scrollX);
            y += v.getY() - (v == this ? 0 : v.scrollY);
        }
        out[0] = Math.round(x);
        out[1] = Math.round(y);
    }
    public final boolean getLocalVisibleRect(Rect r) { r.set(0, 0, getWidth(), getHeight()); return isShown(); }

    /* ---- drawing ---- */

    public void invalidate() { ViewRoot.invalidate(); }
    public void invalidate(Rect dirty) { invalidate(); }
    public void invalidate(int l, int t, int r, int b) { invalidate(); }
    public void postInvalidate() { invalidate(); }
    public void postInvalidateOnAnimation() { invalidate(); }
    public void postInvalidateDelayed(long delay) { postDelayed(new Runnable() { public void run() { invalidate(); } }, delay); }
    public float getAlpha() { return alpha; }
    public void setAlpha(float a) { alpha = a; invalidate(); }
    public Drawable getBackground() { return background; }
    public void setBackground(Drawable d) { background = d; requestLayout(); }
    public void setBackgroundDrawable(Drawable d) { setBackground(d); }
    public void setBackgroundColor(int color) { setBackground(new ColorDrawable(color)); }
    public void setWillNotDraw(boolean skip) { willNotDraw = skip; }
    public boolean willNotDraw() { return willNotDraw; }

    protected void onDraw(Canvas c) {}
    protected void dispatchDraw(Canvas c) {}
    /** The canvas is moved by the scroll position already; the background stays in place. */
    public void draw(Canvas c) {
        if (background != null) {
            background.setBounds(0, 0, getWidth(), getHeight());
            c.translate(scrollX, scrollY);
            background.draw(c);
            c.translate(-scrollX, -scrollY);
        }
        if (!willNotDraw) onDraw(c);
        dispatchDraw(c);
    }

    /* ---- input ---- */

    public void setOnTouchListener(OnTouchListener l) { touchListener = l; }
    public void setOnKeyListener(OnKeyListener l) { keyListener = l; }
    public void setOnGenericMotionListener(OnGenericMotionListener l) { motionListener = l; }
    public void setOnClickListener(OnClickListener l) { clickListener = l; clickable = true; }
    public boolean hasOnClickListeners() { return clickListener != null; }
    public boolean onTouchEvent(MotionEvent e) {
        if (!clickable) return false;
        if (!enabled) { setPressed(false); return true; }
        switch (e.getActionMasked()) {
        case MotionEvent.ACTION_DOWN: setPressed(true); break;
        case MotionEvent.ACTION_MOVE:
            if (e.getX() < 0 || e.getY() < 0 || e.getX() >= getWidth() || e.getY() >= getHeight()) setPressed(false);
            break;
        case MotionEvent.ACTION_UP:
            if (pressed) { setPressed(false); performClick(); }
            break;
        case MotionEvent.ACTION_CANCEL: setPressed(false); break;
        }
        return true;
    }
    public boolean performClick() {
        if (clickListener == null) return false;
        clickListener.onClick(this);
        return true;
    }
    public boolean callOnClick() { return performClick(); }
    public boolean onKeyDown(int keyCode, KeyEvent e) { return false; }
    public boolean onKeyUp(int keyCode, KeyEvent e) { return false; }
    public boolean onGenericMotionEvent(MotionEvent e) { return false; }

    public boolean dispatchTouchEvent(MotionEvent e) {
        if (touchListener != null && enabled && touchListener.onTouch(this, e)) return true;
        return onTouchEvent(e);
    }
    /** Focus is not tracked: every visible view is offered each key and joystick movement. */
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (keyListener != null && keyListener.onKey(this, e.getKeyCode(), e)) return true;
        return e.getAction() == KeyEvent.ACTION_DOWN ? onKeyDown(e.getKeyCode(), e) : onKeyUp(e.getKeyCode(), e);
    }
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (motionListener != null && motionListener.onGenericMotion(this, e)) return true;
        return onGenericMotionEvent(e);
    }

    // host side
    /** The first visible SurfaceView in this subtree, or null. */
    SurfaceView henge_surfaceView() { return null; }
    /** Whether this subtree may draw something besides surfaces. */
    boolean henge_hasContent() { return !willNotDraw || background != null; }
}
