package android.graphics.drawable;

import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Rect;

public abstract class Drawable {
    private Rect bounds = new Rect();

    public abstract void draw(Canvas canvas);
    public abstract void setAlpha(int alpha);
    public abstract void setColorFilter(ColorFilter filter);
    public abstract int getOpacity();

    public void setBounds(int l, int t, int r, int b) {
        if (bounds.left == l && bounds.top == t && bounds.right == r && bounds.bottom == b) return;
        bounds.set(l, t, r, b);
        onBoundsChange(bounds);
    }
    public void setBounds(Rect r) { setBounds(r.left, r.top, r.right, r.bottom); }
    public final Rect getBounds() { return bounds; }
    public final Rect copyBounds() { return new Rect(bounds); }
    protected void onBoundsChange(Rect r) {}
    public int getIntrinsicWidth() { return -1; }
    public int getIntrinsicHeight() { return -1; }
    public int getMinimumWidth() { return Math.max(0, getIntrinsicWidth()); }
    public int getMinimumHeight() { return Math.max(0, getIntrinsicHeight()); }
    public int getAlpha() { return 255; }
    public boolean isStateful() { return false; }
    public Drawable mutate() { return this; }
    /** Repaints the window: drawables do not know their view. */
    public void invalidateSelf() { android.view.ViewRoot.invalidate(); }
}
