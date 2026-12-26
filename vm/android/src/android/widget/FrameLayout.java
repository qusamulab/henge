package android.widget;

import android.content.Context;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;

public class FrameLayout extends ViewGroup {
    public static class LayoutParams extends ViewGroup.MarginLayoutParams {
        public int gravity = -1;
        public LayoutParams(int w, int h, int gravity) { super(w, h); this.gravity = gravity; }
        public LayoutParams(int w, int h) { super(w, h); }
        public LayoutParams(ViewGroup.LayoutParams p) { super(p); }
        public LayoutParams(ViewGroup.MarginLayoutParams p) { super(p); }
        public LayoutParams(LayoutParams p) { super(p); gravity = p.gravity; }
    }

    public FrameLayout(Context c) { super(c); }
    public FrameLayout(Context c, android.util.AttributeSet attrs) { super(c); }
    public FrameLayout(Context c, android.util.AttributeSet attrs, int style) { super(c); }

    protected LayoutParams generateDefaultLayoutParams() { return new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT); }
    protected ViewGroup.LayoutParams generateLayoutParams(ViewGroup.LayoutParams p) { return new LayoutParams(p); }
    protected boolean checkLayoutParams(ViewGroup.LayoutParams p) { return p instanceof LayoutParams; }

    protected void onMeasure(int widthSpec, int heightSpec) {
        int w = 0, h = 0;
        boolean fixed = MeasureSpec.getMode(widthSpec) == MeasureSpec.EXACTLY && MeasureSpec.getMode(heightSpec) == MeasureSpec.EXACTLY;
        for (int i = 0; i < getChildCount(); i++) {
            View v = getChildAt(i);
            if (v.getVisibility() == GONE) continue;
            measureChildWithMargins(v, widthSpec, 0, heightSpec, 0);
            MarginLayoutParams p = (MarginLayoutParams) v.getLayoutParams();
            w = Math.max(w, v.getMeasuredWidth() + p.leftMargin + p.rightMargin);
            h = Math.max(h, v.getMeasuredHeight() + p.topMargin + p.bottomMargin);
        }
        w = Math.max(w + getPaddingLeft() + getPaddingRight(), getSuggestedMinimumWidth());
        h = Math.max(h + getPaddingTop() + getPaddingBottom(), getSuggestedMinimumHeight());
        setMeasuredDimension(resolveSize(w, widthSpec), resolveSize(h, heightSpec));
        if (fixed) return;
        // children that match this view had to wait for its size
        int widthNow = MeasureSpec.makeMeasureSpec(getMeasuredWidth(), MeasureSpec.EXACTLY), heightNow = MeasureSpec.makeMeasureSpec(getMeasuredHeight(), MeasureSpec.EXACTLY);
        for (int i = 0; i < getChildCount(); i++) {
            View v = getChildAt(i);
            ViewGroup.LayoutParams p = v.getLayoutParams();
            if (v.getVisibility() == GONE || p.width != LayoutParams.MATCH_PARENT && p.height != LayoutParams.MATCH_PARENT) continue;
            measureChildWithMargins(v, p.width == LayoutParams.MATCH_PARENT ? widthNow : widthSpec, 0, p.height == LayoutParams.MATCH_PARENT ? heightNow : heightSpec, 0);
        }
    }
    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        for (int i = 0; i < getChildCount(); i++) {
            View v = getChildAt(i);
            if (v.getVisibility() == GONE) continue;
            LayoutParams p = (LayoutParams) v.getLayoutParams();
            int gravity = p.gravity < 0 ? Gravity.TOP | Gravity.LEFT : p.gravity, w = v.getMeasuredWidth(), h = v.getMeasuredHeight();
            int x = Gravity.henge_x(gravity, getPaddingLeft() + p.leftMargin, r - l - getPaddingRight() - p.rightMargin, w);
            int y = Gravity.henge_y(gravity, getPaddingTop() + p.topMargin, b - t - getPaddingBottom() - p.bottomMargin, h);
            v.layout(x, y, x + w, y + h);
        }
    }
}
