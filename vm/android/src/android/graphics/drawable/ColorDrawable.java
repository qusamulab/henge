package android.graphics.drawable;

import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Paint;

public class ColorDrawable extends Drawable {
    private final Paint paint = new Paint();
    private int color;

    public ColorDrawable() { this(0); }
    public ColorDrawable(int c) { setColor(c); }
    public int getColor() { return color; }
    public void setColor(int c) { color = c; paint.setColor(c); invalidateSelf(); }
    public void draw(Canvas canvas) { if (paint.getAlpha() != 0) canvas.drawRect(getBounds(), paint); }
    public int getAlpha() { return paint.getAlpha(); }
    public void setAlpha(int alpha) { paint.setAlpha((color >>> 24) * alpha / 255); invalidateSelf(); }
    public void setColorFilter(ColorFilter filter) {}
    public int getOpacity() { return paint.getAlpha() == 255 ? -1 : paint.getAlpha() == 0 ? -2 : -3; }
}
