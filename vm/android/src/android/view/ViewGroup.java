package android.view;

import android.content.Context;
import android.graphics.Canvas;
import java.util.ArrayList;

public abstract class ViewGroup extends View implements ViewParent, ViewManager {
    public static class LayoutParams {
        public static final int MATCH_PARENT = -1, FILL_PARENT = -1, WRAP_CONTENT = -2;
        public int width, height;
        public LayoutParams(int w, int h) { width = w; height = h; }
        public LayoutParams(LayoutParams p) { this(p.width, p.height); }
    }
    public static class MarginLayoutParams extends LayoutParams {
        public int leftMargin, topMargin, rightMargin, bottomMargin;
        public MarginLayoutParams(int w, int h) { super(w, h); }
        public MarginLayoutParams(LayoutParams p) {
            super(p);
            if (!(p instanceof MarginLayoutParams)) return;
            MarginLayoutParams m = (MarginLayoutParams) p;
            setMargins(m.leftMargin, m.topMargin, m.rightMargin, m.bottomMargin);
        }
        public MarginLayoutParams(MarginLayoutParams p) { this((LayoutParams) p); }
        public void setMargins(int l, int t, int r, int b) { leftMargin = l; topMargin = t; rightMargin = r; bottomMargin = b; }
        public void setMarginStart(int m) { leftMargin = m; }
        public void setMarginEnd(int m) { rightMargin = m; }
        public int getMarginStart() { return leftMargin; }
        public int getMarginEnd() { return rightMargin; }
    }

    private final ArrayList<View> children = new ArrayList<View>();
    private View touched; // takes the rest of the gesture it accepted the start of
    private boolean clipChildren = true, disallowIntercept;

    public ViewGroup(Context c) { super(c); setWillNotDraw(true); }
    public ViewGroup(Context c, android.util.AttributeSet attrs) { this(c); }
    public ViewGroup(Context c, android.util.AttributeSet attrs, int style) { this(c); }

    /* ---- children ---- */

    public int getChildCount() { return children.size(); }
    public View getChildAt(int i) { return i < 0 || i >= children.size() ? null : children.get(i); }
    public int indexOfChild(View v) { return children.indexOf(v); }
    protected LayoutParams generateDefaultLayoutParams() { return new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT); }
    protected LayoutParams generateLayoutParams(LayoutParams p) { return p; }
    protected boolean checkLayoutParams(LayoutParams p) { return p != null; }
    public void addView(View v) { addView(v, -1); }
    public void addView(View v, int index) { addView(v, index, v.getLayoutParams() != null ? v.getLayoutParams() : generateDefaultLayoutParams()); }
    public void addView(View v, LayoutParams p) { addView(v, -1, p); }
    public void addView(View v, int w, int h) {
        LayoutParams p = generateDefaultLayoutParams();
        p.width = w;
        p.height = h;
        addView(v, -1, p);
    }
    public void addView(View v, int index, LayoutParams p) {
        if (v.parent != null) throw new IllegalStateException("The specified child already has a parent. You must call removeView() on the child's parent first.");
        v.parent = this;
        v.setLayoutParams(checkLayoutParams(p) ? p : generateLayoutParams(p));
        children.add(index < 0 ? children.size() : index, v);
        if (isAttachedToWindow()) v.henge_setAttached(true);
        requestLayout();
    }
    public void removeView(View v) { int i = children.indexOf(v); if (i >= 0) removeViewAt(i); }
    public void removeViewInLayout(View v) { removeView(v); }
    public void removeViewAt(int i) {
        View v = children.remove(i);
        v.henge_setAttached(false);
        v.parent = null;
        if (touched == v) touched = null;
        requestLayout();
    }
    public void removeAllViews() { while (!children.isEmpty()) removeViewAt(children.size() - 1); }
    public void bringChildToFront(View v) { if (children.remove(v)) children.add(v); invalidate(); }

    View henge_find(int id) {
        View found = super.henge_find(id);
        for (int i = 0; found == null && i < children.size(); i++) found = children.get(i).henge_find(id);
        return found;
    }
    void henge_setAttached(boolean on) {
        super.henge_setAttached(on);
        for (View v : children.toArray(new View[children.size()])) v.henge_setAttached(on);
    }
    public void dispatchWindowFocusChanged(boolean hasFocus) {
        super.dispatchWindowFocusChanged(hasFocus);
        for (View v : children.toArray(new View[children.size()])) v.dispatchWindowFocusChanged(hasFocus);
    }

    /* ---- measuring and layout ---- */

    protected abstract void onLayout(boolean changed, int l, int t, int r, int b);

    /** What a child asking for `size` (pixels, MATCH_PARENT or WRAP_CONTENT) may be, inside a parent limited by spec. */
    public static int getChildMeasureSpec(int spec, int padding, int size) {
        int mode = MeasureSpec.getMode(spec), room = Math.max(0, MeasureSpec.getSize(spec) - padding);
        if (size >= 0) return MeasureSpec.makeMeasureSpec(size, MeasureSpec.EXACTLY);
        if (mode == MeasureSpec.UNSPECIFIED) return MeasureSpec.makeMeasureSpec(room, MeasureSpec.UNSPECIFIED);
        return MeasureSpec.makeMeasureSpec(room, size == LayoutParams.MATCH_PARENT ? mode : MeasureSpec.AT_MOST);
    }
    protected void measureChild(View v, int widthSpec, int heightSpec) {
        LayoutParams p = v.getLayoutParams();
        v.measure(getChildMeasureSpec(widthSpec, getPaddingLeft() + getPaddingRight(), p.width),
                  getChildMeasureSpec(heightSpec, getPaddingTop() + getPaddingBottom(), p.height));
    }
    protected void measureChildren(int widthSpec, int heightSpec) {
        for (int i = 0; i < children.size(); i++) if (children.get(i).getVisibility() != GONE) measureChild(children.get(i), widthSpec, heightSpec);
    }
    protected void measureChildWithMargins(View v, int widthSpec, int widthUsed, int heightSpec, int heightUsed) {
        MarginLayoutParams p = (MarginLayoutParams) v.getLayoutParams();
        v.measure(getChildMeasureSpec(widthSpec, getPaddingLeft() + getPaddingRight() + p.leftMargin + p.rightMargin + widthUsed, p.width),
                  getChildMeasureSpec(heightSpec, getPaddingTop() + getPaddingBottom() + p.topMargin + p.bottomMargin + heightUsed, p.height));
    }

    /* ---- drawing ---- */

    public void setClipChildren(boolean on) { clipChildren = on; invalidate(); }
    public void setClipToPadding(boolean on) {}
    protected void dispatchDraw(Canvas c) {
        for (int i = 0; i < children.size(); i++) if (children.get(i).getVisibility() == VISIBLE) drawChild(c, children.get(i), 0);
    }
    protected boolean drawChild(Canvas c, View v, long time) {
        int count = c.save();
        c.translate(v.getX(), v.getY());
        boolean visible = !clipChildren || c.clipRect(0, 0, v.getWidth(), v.getHeight());
        if (visible) {
            if (v.getAlpha() < 1) c.saveLayerAlpha(null, Math.max(0, (int) (v.getAlpha() * 255)));
            c.translate(-v.getScrollX(), -v.getScrollY());
            v.draw(c);
        }
        c.restoreToCount(count);
        return false;
    }

    /* ---- input: a gesture belongs to the child that accepted its first finger ---- */

    public boolean onInterceptTouchEvent(MotionEvent e) { return false; }
    public void requestDisallowInterceptTouchEvent(boolean disallow) {
        disallowIntercept = disallow;
        if (parent != null) parent.requestDisallowInterceptTouchEvent(disallow);
    }
    private boolean contains(View v, MotionEvent e) {
        float x = e.getX() + getScrollX() - v.getX(), y = e.getY() + getScrollY() - v.getY();
        return x >= 0 && y >= 0 && x < v.getWidth() && y < v.getHeight();
    }
    private boolean dispatchTo(View v, MotionEvent e) {
        float dx = getScrollX() - v.getX(), dy = getScrollY() - v.getY();
        e.offsetLocation(dx, dy);
        try { return v.dispatchTouchEvent(e); }
        finally { e.offsetLocation(-dx, -dy); }
    }
    public boolean dispatchTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            touched = null;
            disallowIntercept = false;
            if (!onInterceptTouchEvent(e))
                for (int i = children.size() - 1; i >= 0; i--) { // topmost first
                    if (i >= children.size()) continue; // the listener removed views
                    View v = children.get(i);
                    if (v.getVisibility() == VISIBLE && contains(v, e) && dispatchTo(v, e)) {
                        if (v.parent == this) touched = v;
                        return true;
                    }
                }
        } else if (touched != null) {
            View v = touched;
            if (!disallowIntercept && onInterceptTouchEvent(e)) {
                touched = null;
                int original = e.getAction();
                e.setAction(MotionEvent.ACTION_CANCEL);
                dispatchTo(v, e);
                e.setAction(original);
                return true;
            }
            if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) touched = null;
            return dispatchTo(v, e);
        }
        return super.dispatchTouchEvent(e);
    }
    public boolean dispatchKeyEvent(KeyEvent e) {
        for (int i = children.size() - 1; i >= 0; i--) {
            View v = getChildAt(i);
            if (v != null && v.getVisibility() == VISIBLE && v.dispatchKeyEvent(e)) return true;
        }
        return super.dispatchKeyEvent(e);
    }
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        for (int i = children.size() - 1; i >= 0; i--) {
            View v = getChildAt(i);
            if (v != null && v.getVisibility() == VISIBLE && v.dispatchGenericMotionEvent(e)) return true;
        }
        return super.dispatchGenericMotionEvent(e);
    }

    // host side
    SurfaceView henge_surfaceView() {
        for (int i = 0; i < children.size(); i++) {
            SurfaceView v = children.get(i).getVisibility() == VISIBLE ? children.get(i).henge_surfaceView() : null;
            if (v != null) return v;
        }
        return null;
    }
    boolean henge_hasContent() {
        if (super.henge_hasContent()) return true;
        for (int i = 0; i < children.size(); i++) if (children.get(i).getVisibility() == VISIBLE && children.get(i).henge_hasContent()) return true;
        return false;
    }
}
