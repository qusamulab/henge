package android.graphics;

/** Draws into a Bitmap with Core Graphics (vm/natives/natives_canvas.c). */
public class Canvas {
    public static final int ALL_SAVE_FLAG = 0x1f;
    public enum EdgeType { BW, AA }

    private Bitmap bitmap;
    private long peer; // the native context, released with this object

    public Canvas() {}
    public Canvas(Bitmap b) { setBitmap(b); }
    public void setBitmap(Bitmap b) {
        if (b != null) b.checkMutable();
        bitmap = b;
        peer = create(b == null ? null : b.pixels, getWidth(), getHeight());
    }

    public int getWidth() { return bitmap == null ? 0 : bitmap.getWidth(); }
    public int getHeight() { return bitmap == null ? 0 : bitmap.getHeight(); }
    public boolean isOpaque() { return bitmap != null && !bitmap.hasAlpha(); }
    public boolean isHardwareAccelerated() { return false; }
    public int getDensity() { return 0; }
    public void setDensity(int density) {}
    public int getMaximumBitmapWidth() { return 32766; }
    public int getMaximumBitmapHeight() { return 32766; }

    /* ---- natives; peer 0 draws nothing ---- */

    private native long create(int[] pixels, int width, int height);
    /** alpha < 255 or layer: what follows is composed into a layer first. Returns the save count before. */
    private static native int save(long peer, boolean layer, int alpha, int mode, float l, float t, float r, float b);
    private static native int saveCount(long peer);
    private static native void restoreTo(long peer, int count);
    private static native void concat(long peer, float sx, float kx, float tx, float ky, float sy, float ty);
    private static native void setMatrix(long peer, float[] m);
    private static native void getMatrix(long peer, float[] m);
    private static native void clipRect(long peer, float l, float t, float r, float b);
    private static native void clipPath(long peer, Path path, boolean out);
    /** Returns whether anything is left to draw to. */
    private static native boolean clipBounds(long peer, int[] bounds);
    private static native void drawColor(long peer, int color, int mode);
    private static native void drawPaint(long peer, Paint paint);
    private static final int RECT = 0, OVAL = 1, ROUND_RECT = 2, LINE = 3;
    private static native void drawShape(long peer, int shape, float l, float t, float r, float b, float rx, float ry, Paint paint);
    private static native void drawPath(long peer, Path path, Paint paint);
    /** step 4: separate lines, 2: points. */
    private static native void drawPoints(long peer, float[] points, int offset, int count, int step, Paint paint);
    private static native void drawText(long peer, String text, int start, int end, float x, float y, Paint paint);
    private static native void drawBitmap(long peer, int[] pixels, int width, int height, float sl, float st, float sr, float sb,
                                          float dl, float dt, float dr, float db, Paint paint);

    /* ---- state ---- */

    public int save() { return save(peer, false, 255, 3, 0, 0, 0, 0); }
    public int saveLayer(RectF bounds, Paint p) {
        RectF r = bounds == null ? new RectF() : bounds;
        return saveLayer(r.left, r.top, r.right, r.bottom, p);
    }
    public int saveLayer(float l, float t, float r, float b, Paint p) {
        int mode = p == null || p.getXfermode() == null ? 3 : p.getXfermode().mode;
        return save(peer, true, p == null ? 255 : p.getAlpha(), mode, l, t, r, b);
    }
    public int saveLayer(RectF bounds, Paint p, int flags) { return saveLayer(bounds, p); }
    public int saveLayerAlpha(RectF bounds, int alpha) {
        RectF r = bounds == null ? new RectF() : bounds;
        return saveLayerAlpha(r.left, r.top, r.right, r.bottom, alpha);
    }
    public int saveLayerAlpha(float l, float t, float r, float b, int alpha) { return save(peer, true, alpha, 3, l, t, r, b); }
    public int getSaveCount() { return saveCount(peer); }
    public void restore() {
        int count = saveCount(peer);
        if (count <= 1) throw new IllegalStateException("Underflow in restore - more restores than saves");
        restoreTo(peer, count - 1);
    }
    public void restoreToCount(int count) {
        if (count < 1) throw new IllegalArgumentException("Underflow in restoreToCount - more restores than saves");
        restoreTo(peer, count);
    }

    public void translate(float dx, float dy) { concat(peer, 1, 0, dx, 0, 1, dy); }
    public void scale(float sx, float sy) { concat(peer, sx, 0, 0, 0, sy, 0); }
    public final void scale(float sx, float sy, float px, float py) { concat(peer, sx, 0, px - sx * px, 0, sy, py - sy * py); }
    public void rotate(float degrees) { Matrix m = new Matrix(); m.setRotate(degrees); concat(m); }
    public final void rotate(float degrees, float px, float py) { Matrix m = new Matrix(); m.setRotate(degrees, px, py); concat(m); }
    public void skew(float sx, float sy) { concat(peer, 1, sx, 0, sy, 1, 0); }
    public void concat(Matrix m) { if (m != null) concat(peer, m.m[0], m.m[1], m.m[2], m.m[3], m.m[4], m.m[5]); }
    public void setMatrix(Matrix m) { setMatrix(peer, (m == null ? new Matrix() : m).m); }
    public void getMatrix(Matrix m) { m.reset(); getMatrix(peer, m.m); }
    public final Matrix getMatrix() { Matrix m = new Matrix(); getMatrix(m); return m; }

    public boolean clipRect(float l, float t, float r, float b) { clipRect(peer, l, t, r, b); return clipBounds(peer, null); }
    public boolean clipRect(int l, int t, int r, int b) { return clipRect((float) l, (float) t, (float) r, (float) b); }
    public boolean clipRect(RectF r) { return clipRect(r.left, r.top, r.right, r.bottom); }
    public boolean clipRect(Rect r) { return clipRect(r.left, r.top, r.right, r.bottom); }
    public boolean clipPath(Path p) { clipPath(peer, p, false); return clipBounds(peer, null); }
    public boolean clipOutPath(Path p) { clipPath(peer, p, true); return clipBounds(peer, null); }
    public boolean clipOutRect(float l, float t, float r, float b) { Path p = new Path(); p.addRect(l, t, r, b, Path.Direction.CW); return clipOutPath(p); }
    public boolean clipOutRect(int l, int t, int r, int b) { return clipOutRect((float) l, (float) t, (float) r, (float) b); }
    public boolean clipOutRect(RectF r) { return clipOutRect(r.left, r.top, r.right, r.bottom); }
    public boolean clipOutRect(Rect r) { return clipOutRect(r.left, r.top, r.right, r.bottom); }
    public final Rect getClipBounds() { Rect r = new Rect(); getClipBounds(r); return r; }
    public boolean getClipBounds(Rect bounds) {
        int[] b = new int[4];
        boolean any = clipBounds(peer, b);
        bounds.set(b[0], b[1], b[2], b[3]);
        return any;
    }
    public boolean quickReject(float l, float t, float r, float b) { return !new RectF(getClipBounds()).intersects(l, t, r, b); }
    public boolean quickReject(RectF r) { return quickReject(r.left, r.top, r.right, r.bottom); }
    public boolean quickReject(float l, float t, float r, float b, EdgeType type) { return quickReject(l, t, r, b); }
    public boolean quickReject(RectF r, EdgeType type) { return quickReject(r); }

    /* ---- drawing ---- */

    public void drawColor(int color) { drawColor(peer, color, 3); }
    public void drawColor(int color, PorterDuff.Mode mode) { drawColor(peer, color, mode.ordinal()); }
    public void drawRGB(int r, int g, int b) { drawColor(Color.rgb(r, g, b)); }
    public void drawARGB(int a, int r, int g, int b) { drawColor(Color.argb(a, r, g, b)); }
    public void drawPaint(Paint p) { drawPaint(peer, p); }

    public void drawRect(float l, float t, float r, float b, Paint p) { drawShape(peer, RECT, l, t, r, b, 0, 0, p); }
    public void drawRect(RectF r, Paint p) { drawRect(r.left, r.top, r.right, r.bottom, p); }
    public void drawRect(Rect r, Paint p) { drawRect(r.left, r.top, r.right, r.bottom, p); }
    public void drawRoundRect(float l, float t, float r, float b, float rx, float ry, Paint p) { drawShape(peer, ROUND_RECT, l, t, r, b, rx, ry, p); }
    public void drawRoundRect(RectF r, float rx, float ry, Paint p) { drawRoundRect(r.left, r.top, r.right, r.bottom, rx, ry, p); }
    public void drawOval(float l, float t, float r, float b, Paint p) { drawShape(peer, OVAL, l, t, r, b, 0, 0, p); }
    public void drawOval(RectF r, Paint p) { drawOval(r.left, r.top, r.right, r.bottom, p); }
    public void drawCircle(float x, float y, float radius, Paint p) { if (radius > 0) drawOval(x - radius, y - radius, x + radius, y + radius, p); }
    public void drawArc(float l, float t, float r, float b, float start, float sweep, boolean useCenter, Paint p) { drawArc(new RectF(l, t, r, b), start, sweep, useCenter, p); }
    public void drawArc(RectF oval, float start, float sweep, boolean useCenter, Paint p) {
        Path path = new Path();
        if (Math.abs(sweep) >= 360) path.addOval(oval, Path.Direction.CW);
        else {
            if (useCenter) path.moveTo(oval.centerX(), oval.centerY());
            path.arcTo(oval, start, sweep);
            if (useCenter) path.close();
        }
        drawPath(path, p);
    }
    public void drawPath(Path path, Paint p) { drawPath(peer, path, p); }
    public void drawLine(float x0, float y0, float x1, float y1, Paint p) { drawShape(peer, LINE, x0, y0, x1, y1, 0, 0, p); }
    public void drawLines(float[] pts, Paint p) { drawLines(pts, 0, pts.length, p); }
    public void drawLines(float[] pts, int offset, int count, Paint p) { Paint.checkRange(pts.length, offset, offset + count); drawPoints(peer, pts, offset, count, 4, p); }
    public void drawPoint(float x, float y, Paint p) { drawPoints(new float[] {x, y}, p); }
    public void drawPoints(float[] pts, Paint p) { drawPoints(pts, 0, pts.length, p); }
    public void drawPoints(float[] pts, int offset, int count, Paint p) { Paint.checkRange(pts.length, offset, offset + count); drawPoints(peer, pts, offset, count, 2, p); }

    public void drawText(String text, float x, float y, Paint p) { drawText(peer, text, 0, text.length(), x, y, p); }
    public void drawText(String text, int start, int end, float x, float y, Paint p) { Paint.checkRange(text.length(), start, end); drawText(peer, text, start, end, x, y, p); }
    public void drawText(CharSequence text, int start, int end, float x, float y, Paint p) { drawText(text.toString(), start, end, x, y, p); }
    public void drawText(char[] text, int index, int count, float x, float y, Paint p) { drawText(new String(text, index, count), x, y, p); }

    private void draw(Bitmap b, float sl, float st, float sr, float sb, float dl, float dt, float dr, float db, Paint p) {
        if (b.pixels == null) throw new RuntimeException("Canvas: trying to use a recycled bitmap");
        drawBitmap(peer, b.pixels, b.getWidth(), b.getHeight(), sl, st, sr, sb, dl, dt, dr, db, p);
    }
    public void drawBitmap(Bitmap b, float left, float top, Paint p) {
        draw(b, 0, 0, b.getWidth(), b.getHeight(), left, top, left + b.getWidth(), top + b.getHeight(), p);
    }
    public void drawBitmap(Bitmap b, Rect src, RectF dst, Paint p) {
        if (src == null) draw(b, 0, 0, b.getWidth(), b.getHeight(), dst.left, dst.top, dst.right, dst.bottom, p);
        else draw(b, src.left, src.top, src.right, src.bottom, dst.left, dst.top, dst.right, dst.bottom, p);
    }
    public void drawBitmap(Bitmap b, Rect src, Rect dst, Paint p) { drawBitmap(b, src, new RectF(dst), p); }
    public void drawBitmap(Bitmap b, Matrix m, Paint p) {
        int count = save();
        concat(m);
        drawBitmap(b, 0, 0, p);
        restoreToCount(count);
    }
}
