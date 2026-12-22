package android.widget;

import android.content.Context;
import android.view.ViewGroup;

/** Children fill it, whatever their parameters say (see ViewGroup). */
public class RelativeLayout extends ViewGroup {
    public static class LayoutParams extends ViewGroup.MarginLayoutParams {
        public LayoutParams(int w, int h) { super(w, h); }
        public void addRule(int verb) {}
        public void addRule(int verb, int subject) {}
    }

    public RelativeLayout(Context c) { super(c); }
    public RelativeLayout(Context c, android.util.AttributeSet attrs) { super(c); }
}
