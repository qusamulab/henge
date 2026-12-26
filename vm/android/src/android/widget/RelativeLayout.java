package android.widget;

import android.content.Context;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;

public class RelativeLayout extends ViewGroup {
    public static final int TRUE = -1, LEFT_OF = 0, RIGHT_OF = 1, ABOVE = 2, BELOW = 3, ALIGN_BASELINE = 4, ALIGN_LEFT = 5, ALIGN_TOP = 6,
        ALIGN_RIGHT = 7, ALIGN_BOTTOM = 8, ALIGN_PARENT_LEFT = 9, ALIGN_PARENT_TOP = 10, ALIGN_PARENT_RIGHT = 11, ALIGN_PARENT_BOTTOM = 12,
        CENTER_IN_PARENT = 13, CENTER_HORIZONTAL = 14, CENTER_VERTICAL = 15, START_OF = 16, END_OF = 17, ALIGN_START = 18, ALIGN_END = 19,
        ALIGN_PARENT_START = 20, ALIGN_PARENT_END = 21;
    private static final int UNSET = Integer.MIN_VALUE;

    public static class LayoutParams extends ViewGroup.MarginLayoutParams {
        private final int[] rules = new int[22]; // 0: not set; the relative ones are stored as left / right
        private int left, top, right, bottom;
        private boolean placed, placing;

        public LayoutParams(int w, int h) { super(w, h); }
        public LayoutParams(ViewGroup.LayoutParams p) { super(p); copy(p); }
        public LayoutParams(ViewGroup.MarginLayoutParams p) { super(p); copy(p); }
        private void copy(ViewGroup.LayoutParams p) { if (p instanceof LayoutParams) System.arraycopy(((LayoutParams) p).rules, 0, rules, 0, 22); }
        private static int absolute(int verb) {
            switch (verb) {
            case START_OF: return LEFT_OF;
            case END_OF: return RIGHT_OF;
            case ALIGN_START: return ALIGN_LEFT;
            case ALIGN_END: return ALIGN_RIGHT;
            case ALIGN_PARENT_START: return ALIGN_PARENT_LEFT;
            case ALIGN_PARENT_END: return ALIGN_PARENT_RIGHT;
            default: return verb;
            }
        }
        public void addRule(int verb) { addRule(verb, TRUE); }
        public void addRule(int verb, int subject) { rules[absolute(verb)] = subject; }
        public void removeRule(int verb) { rules[absolute(verb)] = 0; }
        public int getRule(int verb) { return rules[absolute(verb)]; }
    }

    private int gravity = Gravity.TOP | Gravity.LEFT;

    public RelativeLayout(Context c) { super(c); }
    public RelativeLayout(Context c, android.util.AttributeSet attrs) { super(c); }
    public RelativeLayout(Context c, android.util.AttributeSet attrs, int style) { super(c); }

    public void setGravity(int g) { gravity = g; requestLayout(); }
    public int getGravity() { return gravity; }
    protected ViewGroup.LayoutParams generateDefaultLayoutParams() { return new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT); }
    protected ViewGroup.LayoutParams generateLayoutParams(ViewGroup.LayoutParams p) { return new LayoutParams(p); }
    protected boolean checkLayoutParams(ViewGroup.LayoutParams p) { return p instanceof LayoutParams; }

    /** The placed sibling a rule refers to, or null. */
    private LayoutParams sibling(LayoutParams p, int verb, int width, int height, int widthMode, int heightMode) {
        int id = p.rules[verb];
        if (id == 0 || id == TRUE) return null;
        for (int i = 0; i < getChildCount(); i++) {
            View v = getChildAt(i);
            if (v.getId() != id || v.getVisibility() == GONE) continue;
            place(v, width, height, widthMode, heightMode);
            return (LayoutParams) v.getLayoutParams();
        }
        return null;
    }
    private static int spec(int start, int end, int from, int to, int size, int mode) {
        if (start != UNSET && end != UNSET) return MeasureSpec.makeMeasureSpec(Math.max(0, end - start), MeasureSpec.EXACTLY);
        int room = Math.max(0, (end != UNSET ? end : to) - (start != UNSET ? start : from));
        if (size >= 0) return MeasureSpec.makeMeasureSpec(size, MeasureSpec.EXACTLY);
        if (mode == MeasureSpec.UNSPECIFIED) return MeasureSpec.makeMeasureSpec(0, mode);
        return MeasureSpec.makeMeasureSpec(room, size == LayoutParams.MATCH_PARENT ? MeasureSpec.EXACTLY : MeasureSpec.AT_MOST);
    }

    /** Measures and positions v inside width x height, after the siblings its rules name. */
    private void place(View v, int width, int height, int widthMode, int heightMode) {
        LayoutParams p = (LayoutParams) v.getLayoutParams(), s;
        if (p.placed) return;
        if (p.placing) throw new IllegalStateException("Circular dependencies cannot exist in RelativeLayout");
        p.placing = true;
        int fromX = getPaddingLeft(), toX = width - getPaddingRight(), fromY = getPaddingTop(), toY = height - getPaddingBottom();
        int l = UNSET, t = UNSET, r = UNSET, b = UNSET;
        if ((s = sibling(p, LEFT_OF, width, height, widthMode, heightMode)) != null) r = s.left - s.leftMargin - p.rightMargin;
        if ((s = sibling(p, RIGHT_OF, width, height, widthMode, heightMode)) != null) l = s.right + s.rightMargin + p.leftMargin;
        if ((s = sibling(p, ALIGN_LEFT, width, height, widthMode, heightMode)) != null) l = s.left + p.leftMargin;
        if ((s = sibling(p, ALIGN_RIGHT, width, height, widthMode, heightMode)) != null) r = s.right - p.rightMargin;
        if ((s = sibling(p, ABOVE, width, height, widthMode, heightMode)) != null) b = s.top - s.topMargin - p.bottomMargin;
        if ((s = sibling(p, BELOW, width, height, widthMode, heightMode)) != null) t = s.bottom + s.bottomMargin + p.topMargin;
        if ((s = sibling(p, ALIGN_TOP, width, height, widthMode, heightMode)) != null || (s = sibling(p, ALIGN_BASELINE, width, height, widthMode, heightMode)) != null) t = s.top + p.topMargin;
        if ((s = sibling(p, ALIGN_BOTTOM, width, height, widthMode, heightMode)) != null) b = s.bottom - p.bottomMargin;
        if (p.rules[ALIGN_PARENT_LEFT] != 0) l = fromX + p.leftMargin;
        if (p.rules[ALIGN_PARENT_RIGHT] != 0) r = toX - p.rightMargin;
        if (p.rules[ALIGN_PARENT_TOP] != 0) t = fromY + p.topMargin;
        if (p.rules[ALIGN_PARENT_BOTTOM] != 0) b = toY - p.bottomMargin;

        v.measure(spec(l, r, fromX + p.leftMargin, toX - p.rightMargin, p.width, widthMode), spec(t, b, fromY + p.topMargin, toY - p.bottomMargin, p.height, heightMode));
        int w = v.getMeasuredWidth(), h = v.getMeasuredHeight();
        boolean centerX = p.rules[CENTER_IN_PARENT] != 0 || p.rules[CENTER_HORIZONTAL] != 0, centerY = p.rules[CENTER_IN_PARENT] != 0 || p.rules[CENTER_VERTICAL] != 0;
        p.left = l != UNSET ? l : r != UNSET ? r - w : centerX ? fromX + (toX - fromX - w) / 2 : Gravity.henge_x(gravity, fromX + p.leftMargin, toX - p.rightMargin, w);
        p.top = t != UNSET ? t : b != UNSET ? b - h : centerY ? fromY + (toY - fromY - h) / 2 : Gravity.henge_y(gravity, fromY + p.topMargin, toY - p.bottomMargin, h);
        p.right = p.left + w;
        p.bottom = p.top + h;
        p.placing = false;
        p.placed = true;
    }
    private void placeAll(int width, int height, int widthMode, int heightMode) {
        for (int i = 0; i < getChildCount(); i++) { LayoutParams p = (LayoutParams) getChildAt(i).getLayoutParams(); p.placed = p.placing = false; }
        for (int i = 0; i < getChildCount(); i++) if (getChildAt(i).getVisibility() != GONE) place(getChildAt(i), width, height, widthMode, heightMode);
    }

    protected void onMeasure(int widthSpec, int heightSpec) {
        int widthMode = MeasureSpec.getMode(widthSpec), heightMode = MeasureSpec.getMode(heightSpec);
        int width = MeasureSpec.getSize(widthSpec), height = MeasureSpec.getSize(heightSpec);
        placeAll(width, height, widthMode, heightMode);
        if (widthMode != MeasureSpec.EXACTLY || heightMode != MeasureSpec.EXACTLY) {
            // wrap the children, then place them again: some rules depend on this view's own size
            int w = 0, h = 0;
            for (int i = 0; i < getChildCount(); i++) {
                View v = getChildAt(i);
                if (v.getVisibility() == GONE) continue;
                LayoutParams p = (LayoutParams) v.getLayoutParams();
                boolean floatsX = p.rules[ALIGN_PARENT_RIGHT] != 0 || p.rules[CENTER_IN_PARENT] != 0 || p.rules[CENTER_HORIZONTAL] != 0;
                boolean floatsY = p.rules[ALIGN_PARENT_BOTTOM] != 0 || p.rules[CENTER_IN_PARENT] != 0 || p.rules[CENTER_VERTICAL] != 0;
                w = Math.max(w, floatsX ? getPaddingLeft() + p.leftMargin + v.getMeasuredWidth() + p.rightMargin : p.right + p.rightMargin);
                h = Math.max(h, floatsY ? getPaddingTop() + p.topMargin + v.getMeasuredHeight() + p.bottomMargin : p.bottom + p.bottomMargin);
            }
            width = resolveSize(Math.max(w + getPaddingRight(), getSuggestedMinimumWidth()), widthSpec);
            height = resolveSize(Math.max(h + getPaddingBottom(), getSuggestedMinimumHeight()), heightSpec);
            placeAll(width, height, MeasureSpec.EXACTLY, MeasureSpec.EXACTLY);
        }
        setMeasuredDimension(width, height);
    }
    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        for (int i = 0; i < getChildCount(); i++) {
            View v = getChildAt(i);
            if (v.getVisibility() == GONE) continue;
            LayoutParams p = (LayoutParams) v.getLayoutParams();
            v.layout(p.left, p.top, p.right, p.bottom);
        }
    }
}
