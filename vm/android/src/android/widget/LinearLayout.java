package android.widget;

import android.content.Context;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;

/** Baselines are not aligned: children of a row line up at their top. */
public class LinearLayout extends ViewGroup {
    public static class LayoutParams extends ViewGroup.MarginLayoutParams {
        public float weight;
        public int gravity = -1;
        public LayoutParams(int w, int h, float weight) { super(w, h); this.weight = weight; }
        public LayoutParams(int w, int h) { super(w, h); }
        public LayoutParams(ViewGroup.LayoutParams p) { super(p); }
        public LayoutParams(ViewGroup.MarginLayoutParams p) { super(p); }
        public LayoutParams(LayoutParams p) { super(p); weight = p.weight; gravity = p.gravity; }
    }
    public static final int HORIZONTAL = 0, VERTICAL = 1;

    private boolean vertical;
    private int gravity = Gravity.TOP | Gravity.LEFT, contentLength;
    private float weightSum;

    public LinearLayout(Context c) { super(c); }
    public LinearLayout(Context c, android.util.AttributeSet attrs) { super(c); }
    public LinearLayout(Context c, android.util.AttributeSet attrs, int style) { super(c); }

    public int getOrientation() { return vertical ? VERTICAL : HORIZONTAL; }
    public void setOrientation(int o) { vertical = o == VERTICAL; requestLayout(); }
    public int getGravity() { return gravity; }
    public void setGravity(int g) { gravity = g; requestLayout(); }
    public float getWeightSum() { return weightSum; }
    public void setWeightSum(float sum) { weightSum = sum; requestLayout(); }
    public void setBaselineAligned(boolean on) {}

    protected LayoutParams generateDefaultLayoutParams() { return new LayoutParams(vertical ? LayoutParams.MATCH_PARENT : LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT); }
    protected ViewGroup.LayoutParams generateLayoutParams(ViewGroup.LayoutParams p) { return new LayoutParams(p); }
    protected boolean checkLayoutParams(ViewGroup.LayoutParams p) { return p instanceof LayoutParams; }

    /* "Main" is the direction children follow each other in, "cross" the other one. */

    private int main(View v) { return vertical ? v.getMeasuredHeight() : v.getMeasuredWidth(); }
    private int cross(View v) { return vertical ? v.getMeasuredWidth() : v.getMeasuredHeight(); }
    private int mainMargins(LayoutParams p) { return vertical ? p.topMargin + p.bottomMargin : p.leftMargin + p.rightMargin; }
    private int crossMargins(LayoutParams p) { return vertical ? p.leftMargin + p.rightMargin : p.topMargin + p.bottomMargin; }
    private void measure(View v, int mainSpec, int crossSpec) { if (vertical) v.measure(crossSpec, mainSpec); else v.measure(mainSpec, crossSpec); }

    protected void onMeasure(int widthSpec, int heightSpec) {
        int mainSpec = vertical ? heightSpec : widthSpec, crossSpec = vertical ? widthSpec : heightSpec;
        int mainPadding = vertical ? getPaddingTop() + getPaddingBottom() : getPaddingLeft() + getPaddingRight();
        int crossPadding = vertical ? getPaddingLeft() + getPaddingRight() : getPaddingTop() + getPaddingBottom();
        boolean mainFixed = MeasureSpec.getMode(mainSpec) == MeasureSpec.EXACTLY, crossFixed = MeasureSpec.getMode(crossSpec) == MeasureSpec.EXACTLY;
        int used = 0, widest = 0, n = getChildCount();
        float weights = 0;

        // 1. children at the size they ask for; those with only a weight wait for what is left
        for (int i = 0; i < n; i++) {
            View v = getChildAt(i);
            if (v.getVisibility() == GONE) continue;
            LayoutParams p = (LayoutParams) v.getLayoutParams();
            int size = vertical ? p.height : p.width;
            weights += p.weight;
            used += mainMargins(p);
            if (mainFixed && size == 0 && p.weight > 0) continue;
            measure(v, getChildMeasureSpec(mainSpec, mainPadding + (weights == 0 ? used : mainMargins(p)), size == 0 && p.weight > 0 ? LayoutParams.WRAP_CONTENT : size),
                    getChildMeasureSpec(crossSpec, crossPadding + crossMargins(p), vertical ? p.width : p.height));
            used += main(v);
        }
        int minMain = vertical ? getSuggestedMinimumHeight() : getSuggestedMinimumWidth();
        int length = resolveSize(Math.max(used + mainPadding, minMain), mainSpec);

        // 2. the rest (or what is missing) is shared by weight
        int rest = length - mainPadding - used;
        float sum = weightSum > 0 ? weightSum : weights;
        for (int i = 0; i < n && sum > 0; i++) {
            View v = getChildAt(i);
            if (v.getVisibility() == GONE) continue;
            LayoutParams p = (LayoutParams) v.getLayoutParams();
            if (p.weight <= 0) continue;
            int share = (int) (p.weight * rest / sum), size = vertical ? p.height : p.width;
            rest -= share;
            sum -= p.weight;
            int own = mainFixed && size == 0 ? 0 : main(v);
            measure(v, MeasureSpec.makeMeasureSpec(Math.max(0, own + share), MeasureSpec.EXACTLY),
                    getChildMeasureSpec(crossSpec, crossPadding + crossMargins(p), vertical ? p.width : p.height));
        }

        contentLength = 0;
        for (int i = 0; i < n; i++) {
            View v = getChildAt(i);
            if (v.getVisibility() == GONE) continue;
            LayoutParams p = (LayoutParams) v.getLayoutParams();
            contentLength += main(v) + mainMargins(p);
            widest = Math.max(widest, cross(v) + crossMargins(p));
        }
        int breadth = resolveSize(Math.max(widest + crossPadding, vertical ? getSuggestedMinimumWidth() : getSuggestedMinimumHeight()), crossSpec);
        if (vertical) setMeasuredDimension(breadth, length); else setMeasuredDimension(length, breadth);

        // 3. children as broad as this view had to wait for its size
        for (int i = 0; i < n && !crossFixed; i++) {
            View v = getChildAt(i);
            LayoutParams p = (LayoutParams) v.getLayoutParams();
            if (v.getVisibility() == GONE || (vertical ? p.width : p.height) != LayoutParams.MATCH_PARENT) continue;
            measure(v, MeasureSpec.makeMeasureSpec(main(v), MeasureSpec.EXACTLY),
                    MeasureSpec.makeMeasureSpec(Math.max(0, breadth - crossPadding - crossMargins(p)), MeasureSpec.EXACTLY));
        }
    }

    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        int right = r - l - getPaddingRight(), bottom = b - t - getPaddingBottom();
        int x = vertical ? getPaddingLeft() : Gravity.henge_x(gravity, getPaddingLeft(), right, contentLength);
        int y = vertical ? Gravity.henge_y(gravity, getPaddingTop(), bottom, contentLength) : getPaddingTop();
        for (int i = 0; i < getChildCount(); i++) {
            View v = getChildAt(i);
            if (v.getVisibility() == GONE) continue;
            LayoutParams p = (LayoutParams) v.getLayoutParams();
            int own = p.gravity < 0 ? gravity : p.gravity, w = v.getMeasuredWidth(), h = v.getMeasuredHeight();
            if (vertical) {
                y += p.topMargin;
                int at = Gravity.henge_x(own, x + p.leftMargin, right - p.rightMargin, w);
                v.layout(at, y, at + w, y + h);
                y += h + p.bottomMargin;
            } else {
                x += p.leftMargin;
                int at = Gravity.henge_y(own, y + p.topMargin, bottom - p.bottomMargin, h);
                v.layout(x, at, x + w, at + h);
                x += w + p.rightMargin;
            }
        }
    }
}
