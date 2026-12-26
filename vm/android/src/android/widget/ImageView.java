package android.widget;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Matrix;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.Drawable;
import android.view.View;

public class ImageView extends View {
    public enum ScaleType { MATRIX, FIT_XY, FIT_START, FIT_CENTER, FIT_END, CENTER, CENTER_CROP, CENTER_INSIDE }

    private Drawable image;
    private ScaleType scaleType = ScaleType.FIT_CENTER;
    private Matrix matrix = new Matrix();
    private boolean adjustBounds;

    public ImageView(Context c) { super(c); }
    public ImageView(Context c, android.util.AttributeSet attrs) { super(c); }
    public ImageView(Context c, android.util.AttributeSet attrs, int style) { super(c); }

    public Drawable getDrawable() { return image; }
    public void setImageDrawable(Drawable d) { image = d; requestLayout(); }
    public void setImageBitmap(Bitmap b) { setImageDrawable(b == null ? null : new BitmapDrawable(b)); }
    public ScaleType getScaleType() { return scaleType; }
    public void setScaleType(ScaleType t) { scaleType = t; invalidate(); }
    public Matrix getImageMatrix() { return matrix; }
    public void setImageMatrix(Matrix m) { matrix = new Matrix(m); invalidate(); }
    public void setAdjustViewBounds(boolean on) { adjustBounds = on; requestLayout(); }
    public final void setColorFilter(int color) { setColorFilter(new android.graphics.PorterDuffColorFilter(color, android.graphics.PorterDuff.Mode.SRC_ATOP)); }
    public void setColorFilter(ColorFilter f) { if (image != null) image.setColorFilter(f); invalidate(); }
    public void setImageAlpha(int alpha) { if (image != null) image.setAlpha(alpha); }

    protected void onMeasure(int widthSpec, int heightSpec) {
        int paddingX = getPaddingLeft() + getPaddingRight(), paddingY = getPaddingTop() + getPaddingBottom();
        int iw = image == null ? 0 : Math.max(0, image.getIntrinsicWidth()), ih = image == null ? 0 : Math.max(0, image.getIntrinsicHeight());
        int w = resolveSize(Math.max(iw + paddingX, getSuggestedMinimumWidth()), widthSpec), h = resolveSize(Math.max(ih + paddingY, getSuggestedMinimumHeight()), heightSpec);
        if (adjustBounds && iw > 0 && ih > 0) { // keep the image's shape in whichever direction is free
            if (MeasureSpec.getMode(heightSpec) != MeasureSpec.EXACTLY) h = resolveSize((int) ((long) (w - paddingX) * ih / iw) + paddingY, heightSpec);
            else if (MeasureSpec.getMode(widthSpec) != MeasureSpec.EXACTLY) w = resolveSize((int) ((long) (h - paddingY) * iw / ih) + paddingX, widthSpec);
        }
        setMeasuredDimension(w, h);
    }
    protected void onDraw(Canvas c) {
        if (image == null) return;
        int w = getWidth() - getPaddingLeft() - getPaddingRight(), h = getHeight() - getPaddingTop() - getPaddingBottom();
        int iw = image.getIntrinsicWidth(), ih = image.getIntrinsicHeight();
        int count = c.save();
        c.translate(getPaddingLeft(), getPaddingTop());
        c.clipRect(0, 0, w, h);
        if (iw <= 0 || ih <= 0 || scaleType == ScaleType.FIT_XY) {
            image.setBounds(0, 0, w, h);
        } else {
            image.setBounds(0, 0, iw, ih);
            if (scaleType == ScaleType.MATRIX) c.concat(matrix);
            else {
                float fit = Math.min((float) w / iw, (float) h / ih);
                float scale = scaleType == ScaleType.CENTER ? 1 : scaleType == ScaleType.CENTER_CROP ? Math.max((float) w / iw, (float) h / ih)
                    : scaleType == ScaleType.CENTER_INSIDE ? Math.min(1, fit) : fit;
                float at = scaleType == ScaleType.FIT_START ? 0 : scaleType == ScaleType.FIT_END ? 1 : 0.5f;
                c.translate(Math.round((w - iw * scale) * at), Math.round((h - ih * scale) * at));
                c.scale(scale, scale);
            }
        }
        image.draw(c);
        c.restoreToCount(count);
    }
}
