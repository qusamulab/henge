package android.graphics;

import java.nio.Buffer;

/** Premultiplied ARGB ints in a Java array, whatever the config: arrays never move, so native code draws right into it. */
public final class Bitmap {
    public enum Config { ALPHA_8, RGB_565, ARGB_4444, ARGB_8888, RGBA_F16, HARDWARE, RGBA_1010102 }
    public static final int DENSITY_NONE = 0;

    int[] pixels; // null once recycled
    private final int width, height;
    private final Config config;
    private final boolean mutable;
    private boolean hasAlpha;

    Bitmap(int[] pixels, int width, int height, Config config, boolean mutable) {
        this.pixels = pixels;
        this.width = width;
        this.height = height;
        this.config = config == null ? Config.ARGB_8888 : config;
        this.mutable = mutable;
        hasAlpha = config != Config.RGB_565;
    }

    public static Bitmap createBitmap(int width, int height, Config config) {
        if (width <= 0 || height <= 0) throw new IllegalArgumentException("width and height must be > 0");
        Bitmap b = new Bitmap(new int[width * height], width, height, config, true);
        if (config == Config.RGB_565) b.eraseColor(Color.BLACK);
        return b;
    }
    public static Bitmap createBitmap(int[] colors, int width, int height, Config config) { return createBitmap(colors, 0, width, width, height, config); }
    public static Bitmap createBitmap(int[] colors, int offset, int stride, int width, int height, Config config) {
        Bitmap b = createBitmap(width, height, config);
        b.setPixels(colors, offset, stride, 0, 0, width, height);
        return new Bitmap(b.pixels, width, height, config, false);
    }
    public static Bitmap createBitmap(Bitmap src) { return src; }
    public static Bitmap createBitmap(Bitmap src, int x, int y, int width, int height) { return createBitmap(src, x, y, width, height, null, false); }
    public static Bitmap createBitmap(Bitmap src, int x, int y, int width, int height, Matrix m, boolean filter) {
        src.check();
        if (x < 0 || y < 0 || width <= 0 || height <= 0 || x + width > src.width || y + height > src.height)
            throw new IllegalArgumentException("the region must be within the bitmap");
        RectF bounds = new RectF(0, 0, width, height);
        Matrix transform = new Matrix(m);
        transform.mapRect(bounds);
        Bitmap b = createBitmap(Math.max(1, Math.round(bounds.width())), Math.max(1, Math.round(bounds.height())), Config.ARGB_8888);
        Canvas c = new Canvas(b);
        c.translate(-bounds.left, -bounds.top);
        c.concat(transform);
        Paint p = new Paint();
        p.setFilterBitmap(filter);
        p.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.SRC));
        c.drawBitmap(src, new Rect(x, y, x + width, y + height), new RectF(0, 0, width, height), p);
        return b;
    }
    public static Bitmap createScaledBitmap(Bitmap src, int width, int height, boolean filter) {
        Matrix m = new Matrix();
        m.setScale((float) width / src.width, (float) height / src.height);
        return createBitmap(src, 0, 0, src.width, src.height, m, filter);
    }

    private void check() { if (pixels == null) throw new IllegalStateException("Can't use a recycled bitmap"); }
    void checkMutable() {
        check();
        if (!mutable) throw new IllegalStateException("Immutable bitmap");
    }
    private void checkRegion(int[] array, int offset, int stride, int x, int y, int w, int h) {
        if (x < 0 || y < 0 || w < 0 || h < 0 || x + w > width || y + h > height) throw new IllegalArgumentException("the region must be within the bitmap");
        if (Math.abs(stride) < w) throw new IllegalArgumentException("abs(stride) must be >= width");
        int last = offset + (h - 1) * stride;
        if (w > 0 && h > 0 && (offset < 0 || last < 0 || Math.max(offset, last) + w > array.length)) throw new ArrayIndexOutOfBoundsException();
    }

    public final int getWidth() { return width; }
    public final int getHeight() { return height; }
    public final Config getConfig() { return config; }
    public final boolean isMutable() { return mutable; }
    public final boolean hasAlpha() { return hasAlpha; }
    public void setHasAlpha(boolean alpha) { hasAlpha = alpha; }
    public final boolean isPremultiplied() { return true; }
    public int getDensity() { return DENSITY_NONE; }
    public void setDensity(int density) {}
    public int getScaledWidth(int density) { return width; }
    public int getScaledHeight(int density) { return height; }
    public final int getRowBytes() { return width * 4; }
    public final int getByteCount() { return width * height * 4; }
    public final int getAllocationByteCount() { return getByteCount(); }
    public int getGenerationId() { return 0; }
    public void recycle() { pixels = null; }
    public final boolean isRecycled() { return pixels == null; }

    public Bitmap copy(Config c, boolean isMutable) {
        check();
        int[] p = new int[pixels.length];
        System.arraycopy(pixels, 0, p, 0, p.length);
        return new Bitmap(p, width, height, c, isMutable);
    }
    public void eraseColor(int color) { checkMutable(); fill(pixels, color); }
    public int getPixel(int x, int y) { int[] one = new int[1]; getPixels(one, 0, 1, x, y, 1, 1); return one[0]; }
    public void setPixel(int x, int y, int color) { setPixels(new int[] {color}, 0, 1, x, y, 1, 1); }
    public void getPixels(int[] out, int offset, int stride, int x, int y, int w, int h) {
        check();
        checkRegion(out, offset, stride, x, y, w, h);
        convert(pixels, y * width + x, width, out, offset, stride, w, h, false);
    }
    public void setPixels(int[] in, int offset, int stride, int x, int y, int w, int h) {
        checkMutable();
        checkRegion(in, offset, stride, x, y, w, h);
        convert(in, offset, stride, pixels, y * width + x, width, w, h, true);
    }
    /** RGBA bytes, as Android stores ARGB_8888. */
    public void copyPixelsToBuffer(Buffer dst) {
        check();
        if (dst.remaining() < getByteCount()) throw new RuntimeException("Buffer not large enough for pixels");
        toBuffer(pixels, dst);
        dst.position(dst.position() + getByteCount());
    }

    private static native void fill(int[] pixels, int color);
    private static native void convert(int[] from, int offset, int stride, int[] to, int toOffset, int toStride, int w, int h, boolean premultiply);
    private static native void toBuffer(int[] pixels, Buffer dst);
    /** For ViewRoot: shows the pixels on one of the window's planes. */
    public void henge_present(int plane) { android.view.ViewRoot.show(plane, pixels, width, height); }
    /** For GLUtils: glTexImage2D (or glTexSubImage2D) with the pixels as RGBA bytes. */
    public void henge_texImage(int target, int level, int x, int y, boolean sub) { check(); texImage(pixels, width, height, target, level, x, y, sub); }
    private static native void texImage(int[] pixels, int w, int h, int target, int level, int x, int y, boolean sub);
}
