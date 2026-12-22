package android.widget;

import android.content.Context;
import android.view.ViewGroup;

/** Children fill it, whatever their parameters say (see ViewGroup). */
public class LinearLayout extends ViewGroup {
    public static class LayoutParams extends ViewGroup.MarginLayoutParams {
        public float weight;
        public LayoutParams(int w, int h, float weight) { super(w, h); this.weight = weight; }
        public LayoutParams(int w, int h) { super(w, h); }
    }
    public static final int HORIZONTAL = 0, VERTICAL = 1;

    public LinearLayout(Context c) { super(c); }
    public LinearLayout(Context c, android.util.AttributeSet attrs) { super(c); }
    public void setOrientation(int o) {}
}
