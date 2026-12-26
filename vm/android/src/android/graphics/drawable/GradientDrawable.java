package android.graphics.drawable;

import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Shader;

/** Rectangles and ovals with a fill or a linear gradient, rounded corners and an outline. */
public class GradientDrawable extends Drawable {
    public static final int RECTANGLE = 0, OVAL = 1;
    public enum Orientation { TOP_BOTTOM, TR_BL, RIGHT_LEFT, BR_TL, BOTTOM_TOP, BL_TR, LEFT_RIGHT, TL_BR }

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int shape, color, alpha = 255, width = -1, height = -1;
    private float radius;
    private int[] colors;
    private Orientation orientation = Orientation.TOP_BOTTOM;

    public GradientDrawable() { stroke.setStyle(Paint.Style.STROKE); stroke.setColor(0); }
    public GradientDrawable(Orientation o, int[] c) { this(); orientation = o; colors = c; }

    public void setShape(int s) { shape = s; invalidateSelf(); }
    public void setColor(int c) { color = c; colors = null; invalidateSelf(); }
    public void setColors(int[] c) { colors = c; invalidateSelf(); }
    public void setOrientation(Orientation o) { orientation = o; invalidateSelf(); }
    public void setCornerRadius(float r) { radius = r; invalidateSelf(); }
    public float getCornerRadius() { return radius; }
    public void setStroke(int w, int c) { stroke.setStrokeWidth(w); stroke.setColor(w > 0 ? c : 0); invalidateSelf(); }
    public void setSize(int w, int h) { width = w; height = h; }
    public int getIntrinsicWidth() { return width; }
    public int getIntrinsicHeight() { return height; }
    public int getAlpha() { return alpha; }
    public void setAlpha(int a) { alpha = a; invalidateSelf(); }
    public void setColorFilter(ColorFilter filter) {}
    public int getOpacity() { return -3; }

    private Shader gradient(RectF r) {
        int o = orientation.ordinal(); // clockwise from the top in steps of 45 degrees
        float x0 = o == 0 || o == 4 ? r.left : o >= 1 && o <= 3 ? r.right : r.left, y0 = o == 2 || o == 6 ? r.top : o >= 3 && o <= 5 ? r.bottom : r.top;
        float x1 = o == 0 || o == 4 ? x0 : x0 == r.left ? r.right : r.left, y1 = o == 2 || o == 6 ? y0 : y0 == r.top ? r.bottom : r.top;
        return new LinearGradient(x0, y0, x1, y1, colors, null, Shader.TileMode.CLAMP);
    }
    private void draw(Canvas canvas, RectF r, Paint p) {
        if (shape == OVAL) canvas.drawOval(r, p);
        else if (radius > 0) canvas.drawRoundRect(r, radius, radius, p);
        else canvas.drawRect(r, p);
    }
    public void draw(Canvas canvas) {
        RectF r = new RectF(getBounds());
        float inset = stroke.getStrokeWidth() / 2;
        r.inset(inset, inset);
        fill.setShader(colors == null ? null : gradient(r));
        fill.setColor(colors == null ? color : 0xff000000);
        fill.setAlpha(fill.getAlpha() * alpha / 255);
        draw(canvas, r, fill);
        if (stroke.getAlpha() == 0) return;
        int c = stroke.getColor();
        stroke.setAlpha((c >>> 24) * alpha / 255);
        draw(canvas, r, stroke);
        stroke.setColor(c);
    }
}
