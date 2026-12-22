package android.view;

import android.content.Context;
import java.util.ArrayList;

/** Every child fills its parent: henge shows one full-window surface and lays nothing else out. */
public abstract class ViewGroup extends View {
    public static class LayoutParams {
        public static final int MATCH_PARENT = -1, FILL_PARENT = -1, WRAP_CONTENT = -2;
        public int width, height;
        public LayoutParams(int w, int h) { width = w; height = h; }
    }
    public static class MarginLayoutParams extends LayoutParams {
        public int leftMargin, topMargin, rightMargin, bottomMargin;
        public MarginLayoutParams(int w, int h) { super(w, h); }
        public void setMargins(int l, int t, int r, int b) { leftMargin = l; topMargin = t; rightMargin = r; bottomMargin = b; }
    }

    private final ArrayList<View> children = new ArrayList<View>();
    private View touched; // takes the rest of the gesture it accepted the start of

    public ViewGroup(Context c) { super(c); }
    public ViewGroup(Context c, android.util.AttributeSet attrs) { super(c); }

    public int getChildCount() { return children.size(); }
    public View getChildAt(int i) { return i < 0 || i >= children.size() ? null : children.get(i); }
    public int indexOfChild(View v) { return children.indexOf(v); }
    public void addView(View v) { addView(v, -1); }
    public void addView(View v, int index) { addView(v, index, v.getLayoutParams()); }
    public void addView(View v, LayoutParams p) { addView(v, -1, p); }
    public void addView(View v, int w, int h) { addView(v, -1, new LayoutParams(w, h)); }
    public void addView(View v, int index, LayoutParams p) {
        if (v.parent != null) throw new IllegalStateException("The specified child already has a parent.");
        v.parent = this;
        v.setLayoutParams(p);
        children.add(index < 0 ? children.size() : index, v);
        if (width > 0) v.henge_layout(width, height);
    }
    public void removeView(View v) { int i = children.indexOf(v); if (i >= 0) removeViewAt(i); }
    public void removeViewAt(int i) {
        View v = children.remove(i);
        v.parent = null;
        if (touched == v) touched = null;
    }
    public void removeAllViews() { while (!children.isEmpty()) removeViewAt(children.size() - 1); }

    public View findViewById(int id) {
        View found = super.findViewById(id);
        for (int i = 0; found == null && i < children.size(); i++) found = children.get(i).findViewById(id);
        return found;
    }
    public boolean onInterceptTouchEvent(MotionEvent e) { return false; }
    public boolean dispatchTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            touched = null;
            if (!onInterceptTouchEvent(e))
                for (int i = children.size() - 1; i >= 0; i--) { // topmost first
                    View v = children.get(i);
                    if (v.getVisibility() == VISIBLE && v.dispatchTouchEvent(e)) {
                        touched = v;
                        return true;
                    }
                }
        } else if (touched != null) {
            View v = touched;
            if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) touched = null;
            return v.dispatchTouchEvent(e);
        }
        return super.dispatchTouchEvent(e);
    }
    public boolean dispatchKeyEvent(KeyEvent e) {
        for (int i = children.size() - 1; i >= 0; i--) {
            View v = children.get(i);
            if (v.getVisibility() == VISIBLE && v.dispatchKeyEvent(e)) return true;
        }
        return super.dispatchKeyEvent(e);
    }

    public void henge_layout(int w, int h) {
        super.henge_layout(w, h);
        for (int i = 0; i < children.size(); i++) children.get(i).henge_layout(w, h);
    }
    public SurfaceView henge_surfaceView() {
        for (int i = 0; i < children.size(); i++) {
            SurfaceView v = children.get(i).henge_surfaceView();
            if (v != null) return v;
        }
        return null;
    }
}
