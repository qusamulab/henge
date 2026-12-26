package android.widget;

import android.content.Context;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;

/** Follows the finger; it does not fling. */
public class ScrollView extends FrameLayout {
    private float downY, lastY;
    private boolean dragging;

    public ScrollView(Context c) { super(c); }
    public ScrollView(Context c, android.util.AttributeSet attrs) { super(c); }
    public ScrollView(Context c, android.util.AttributeSet attrs, int style) { super(c); }

    public void setFillViewport(boolean on) {}
    public void setSmoothScrollingEnabled(boolean on) {}

    protected void measureChildWithMargins(View v, int widthSpec, int widthUsed, int heightSpec, int heightUsed) {
        ViewGroup.MarginLayoutParams p = (ViewGroup.MarginLayoutParams) v.getLayoutParams();
        v.measure(getChildMeasureSpec(widthSpec, getPaddingLeft() + getPaddingRight() + p.leftMargin + p.rightMargin + widthUsed, p.width),
                  p.height >= 0 ? MeasureSpec.makeMeasureSpec(p.height, MeasureSpec.EXACTLY) : MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED));
    }
    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        super.onLayout(changed, l, t, r, b);
        scrollTo(getScrollX(), getScrollY());
    }
    private int range() {
        View v = getChildAt(0);
        if (v == null) return 0;
        ViewGroup.MarginLayoutParams p = (ViewGroup.MarginLayoutParams) v.getLayoutParams();
        return Math.max(0, v.getHeight() + p.topMargin + p.bottomMargin - (getHeight() - getPaddingTop() - getPaddingBottom()));
    }
    public void scrollTo(int x, int y) { super.scrollTo(x, Math.max(0, Math.min(y, range()))); }
    public final void smoothScrollTo(int x, int y) { scrollTo(x, y); }
    public final void smoothScrollBy(int dx, int dy) { scrollBy(dx, dy); }
    public boolean fullScroll(int direction) { scrollTo(0, direction == 130 /* FOCUS_DOWN */ ? range() : 0); return true; }

    private void follow(MotionEvent e) {
        float y = e.getY();
        if (!dragging && Math.abs(y - downY) > 8 * getResources().getDisplayMetrics().density) { dragging = true; lastY = y; }
        if (!dragging) return;
        int moved = (int) (lastY - y);
        lastY -= moved;
        if (moved != 0) scrollBy(0, moved);
    }
    public boolean onInterceptTouchEvent(MotionEvent e) {
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN) { downY = lastY = e.getY(); dragging = false; }
        else if (e.getActionMasked() == MotionEvent.ACTION_MOVE && range() > 0) follow(e);
        return dragging;
    }
    public boolean onTouchEvent(MotionEvent e) {
        if (e.getActionMasked() == MotionEvent.ACTION_MOVE) follow(e);
        return true;
    }
}
