package android.graphics;

/** Native drawing code reads these fields directly (vm/natives/natives_canvas.c). */
public class Paint {
    public enum Style { FILL, STROKE, FILL_AND_STROKE }
    public enum Cap { BUTT, ROUND, SQUARE }
    public enum Join { MITER, ROUND, BEVEL }
    public enum Align { LEFT, CENTER, RIGHT }
    public static class FontMetrics { public float top, ascent, descent, bottom, leading; }
    public static class FontMetricsInt { public int top, ascent, descent, bottom, leading; }

    public static final int ANTI_ALIAS_FLAG = 1, FILTER_BITMAP_FLAG = 2, DITHER_FLAG = 4, UNDERLINE_TEXT_FLAG = 8, STRIKE_THRU_TEXT_FLAG = 16,
        FAKE_BOLD_TEXT_FLAG = 32, LINEAR_TEXT_FLAG = 64, SUBPIXEL_TEXT_FLAG = 128;

    private int flags, color = Color.BLACK, style, cap, join, align, mode = 3; // mode: PorterDuff.Mode.SRC_OVER
    private float strokeWidth, strokeMiter = 4, textSize = 12, textScaleX = 1, textSkewX;
    private Typeface typeface;
    private Shader shader;
    private ColorFilter colorFilter;
    private Xfermode xfermode;

    public Paint() { this(0); }
    public Paint(int flags) { this.flags = flags | FILTER_BITMAP_FLAG; }
    public Paint(Paint p) { set(p); }

    public void reset() { set(new Paint()); }
    public void set(Paint p) {
        flags = p.flags; color = p.color; style = p.style; cap = p.cap; join = p.join; align = p.align; mode = p.mode;
        strokeWidth = p.strokeWidth; strokeMiter = p.strokeMiter; textSize = p.textSize; textScaleX = p.textScaleX; textSkewX = p.textSkewX;
        typeface = p.typeface; shader = p.shader; colorFilter = p.colorFilter; xfermode = p.xfermode;
    }

    private boolean has(int flag) { return (flags & flag) != 0; }
    private void put(int flag, boolean on) { flags = on ? flags | flag : flags & ~flag; }
    public int getFlags() { return flags; }
    public void setFlags(int f) { flags = f; }
    public final boolean isAntiAlias() { return has(ANTI_ALIAS_FLAG); }
    public void setAntiAlias(boolean on) { put(ANTI_ALIAS_FLAG, on); }
    public final boolean isFilterBitmap() { return has(FILTER_BITMAP_FLAG); }
    public void setFilterBitmap(boolean on) { put(FILTER_BITMAP_FLAG, on); }
    public final boolean isDither() { return has(DITHER_FLAG); }
    public void setDither(boolean on) { put(DITHER_FLAG, on); }
    public final boolean isUnderlineText() { return has(UNDERLINE_TEXT_FLAG); }
    public void setUnderlineText(boolean on) { put(UNDERLINE_TEXT_FLAG, on); }
    public final boolean isFakeBoldText() { return has(FAKE_BOLD_TEXT_FLAG); }
    public void setFakeBoldText(boolean on) { put(FAKE_BOLD_TEXT_FLAG, on); }
    public void setSubpixelText(boolean on) { put(SUBPIXEL_TEXT_FLAG, on); }
    public void setLinearText(boolean on) { put(LINEAR_TEXT_FLAG, on); }

    public int getColor() { return color; }
    public void setColor(int c) { color = c; }
    public void setARGB(int a, int r, int g, int b) { color = Color.argb(a, r, g, b); }
    public int getAlpha() { return color >>> 24; }
    public void setAlpha(int a) { color = color & 0xffffff | a << 24; }
    public Style getStyle() { return Style.values()[style]; }
    public void setStyle(Style s) { style = s.ordinal(); }
    public float getStrokeWidth() { return strokeWidth; }
    public void setStrokeWidth(float w) { strokeWidth = w; }
    public float getStrokeMiter() { return strokeMiter; }
    public void setStrokeMiter(float m) { strokeMiter = m; }
    public Cap getStrokeCap() { return Cap.values()[cap]; }
    public void setStrokeCap(Cap c) { cap = c.ordinal(); }
    public Join getStrokeJoin() { return Join.values()[join]; }
    public void setStrokeJoin(Join j) { join = j.ordinal(); }
    public Shader getShader() { return shader; }
    public Shader setShader(Shader s) { return shader = s; }
    public ColorFilter getColorFilter() { return colorFilter; }
    public ColorFilter setColorFilter(ColorFilter f) { return colorFilter = f; }
    public Xfermode getXfermode() { return xfermode; }
    public Xfermode setXfermode(Xfermode x) { mode = x == null ? 3 : x.mode; return xfermode = x; }

    public float getTextSize() { return textSize; }
    public void setTextSize(float s) { if (s > 0) textSize = s; }
    public float getTextScaleX() { return textScaleX; }
    public void setTextScaleX(float s) { textScaleX = s; }
    public float getTextSkewX() { return textSkewX; }
    public void setTextSkewX(float s) { textSkewX = s; }
    public Align getTextAlign() { return Align.values()[align]; }
    public void setTextAlign(Align a) { align = a.ordinal(); }
    public Typeface getTypeface() { return typeface; }
    public Typeface setTypeface(Typeface t) { return typeface = t; }

    /** ascent, descent, leading */
    private native void metrics(float[] out);
    /** The advance width; the ink bounds go to a non-null array: left, top, right, bottom around the origin. */
    private native float measure(String text, int start, int end, int[] bounds);

    public float ascent() { float[] m = new float[3]; metrics(m); return m[0]; }
    public float descent() { float[] m = new float[3]; metrics(m); return m[1]; }
    public float getFontSpacing() { return getFontMetrics(null); }
    public FontMetrics getFontMetrics() { FontMetrics f = new FontMetrics(); getFontMetrics(f); return f; }
    public float getFontMetrics(FontMetrics f) {
        float[] m = new float[3];
        metrics(m);
        if (f != null) { f.top = f.ascent = m[0]; f.bottom = f.descent = m[1]; f.leading = m[2]; }
        return m[1] - m[0] + m[2];
    }
    public FontMetricsInt getFontMetricsInt() { FontMetricsInt f = new FontMetricsInt(); getFontMetricsInt(f); return f; }
    public int getFontMetricsInt(FontMetricsInt f) {
        float[] m = new float[3];
        metrics(m);
        int ascent = Math.round(m[0]), descent = Math.round(m[1]), leading = Math.round(m[2]);
        if (f != null) { f.top = f.ascent = ascent; f.bottom = f.descent = descent; f.leading = leading; }
        return descent - ascent + leading;
    }

    static void checkRange(int length, int start, int end) {
        if ((start | end | end - start | length - end) < 0) throw new IndexOutOfBoundsException();
    }
    public float measureText(String text) { return measureText(text, 0, text.length()); }
    public float measureText(String text, int start, int end) { checkRange(text.length(), start, end); return measure(text, start, end, null); }
    public float measureText(CharSequence text, int start, int end) { return measureText(text.toString(), start, end); }
    public float measureText(char[] text, int index, int count) { return measureText(new String(text, index, count)); }
    public void getTextBounds(String text, int start, int end, Rect bounds) {
        checkRange(text.length(), start, end);
        int[] b = new int[4];
        measure(text, start, end, b);
        bounds.set(b[0], b[1], b[2], b[3]);
    }
    public void getTextBounds(char[] text, int index, int count, Rect bounds) { getTextBounds(new String(text, index, count), 0, count, bounds); }
    public int breakText(String text, boolean forwards, float maxWidth, float[] measuredWidth) {
        int n = text.length(), low = 0, high = n;
        while (low < high) { // the longest run that fits
            int mid = (low + high + 1) / 2;
            if ((forwards ? measureText(text, 0, mid) : measureText(text, n - mid, n)) <= maxWidth) low = mid; else high = mid - 1;
        }
        if (measuredWidth != null && measuredWidth.length > 0) measuredWidth[0] = forwards ? measureText(text, 0, low) : measureText(text, n - low, n);
        return low;
    }
}
