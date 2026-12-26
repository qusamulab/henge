package android.graphics.drawable;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Paint;

public class BitmapDrawable extends Drawable {
    private final Paint paint = new Paint();
    private final Bitmap bitmap;

    public BitmapDrawable(Bitmap b) { bitmap = b; }
    public BitmapDrawable(android.content.res.Resources r, Bitmap b) { this(b); }
    public final Bitmap getBitmap() { return bitmap; }
    public final Paint getPaint() { return paint; }
    public void draw(Canvas canvas) { if (bitmap != null) canvas.drawBitmap(bitmap, null, getBounds(), paint); }
    public int getAlpha() { return paint.getAlpha(); }
    public void setAlpha(int alpha) { paint.setAlpha(alpha); invalidateSelf(); }
    public void setColorFilter(ColorFilter filter) { paint.setColorFilter(filter); invalidateSelf(); }
    public int getOpacity() { return -3; }
    public int getIntrinsicWidth() { return bitmap == null ? -1 : bitmap.getWidth(); }
    public int getIntrinsicHeight() { return bitmap == null ? -1 : bitmap.getHeight(); }
}
