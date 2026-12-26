package android.graphics;

import android.content.res.AssetManager;
import java.io.InputStream;

/** One of iOS's fonts standing in for Android's families, or a font file from the APK's assets. */
public class Typeface {
    public static final int NORMAL = 0, BOLD = 1, ITALIC = 2, BOLD_ITALIC = 3;
    private static final int SANS = 0, SERIF_FAMILY = 1, MONO = 2;

    public static final Typeface DEFAULT = new Typeface(SANS, NORMAL, 0), DEFAULT_BOLD = new Typeface(SANS, BOLD, 0),
        SANS_SERIF = DEFAULT, SERIF = new Typeface(SERIF_FAMILY, NORMAL, 0), MONOSPACE = new Typeface(MONO, NORMAL, 0);

    final int family, style;
    long font; // a native font shared by derived typefaces, kept by `file`
    private Typeface file;

    private Typeface(int family, int style, long font) { this.family = family; this.style = style; this.font = font; }

    public int getStyle() { return style; }
    public final boolean isBold() { return (style & BOLD) != 0; }
    public final boolean isItalic() { return (style & ITALIC) != 0; }

    public static Typeface defaultFromStyle(int style) { return create(DEFAULT, style); }
    public static Typeface create(Typeface t, int style) {
        if (t == null) t = DEFAULT;
        if (t.style == style) return t;
        Typeface derived = new Typeface(t.family, style, t.font);
        derived.file = t.file != null ? t.file : t;
        return derived;
    }
    public static Typeface create(String name, int style) {
        Typeface t = name == null ? DEFAULT : name.startsWith("serif") ? SERIF : name.indexOf("mono") >= 0 ? MONOSPACE : DEFAULT;
        return create(t, style);
    }
    public static Typeface createFromAsset(AssetManager assets, String path) {
        try {
            InputStream in = assets.open(path);
            Typeface t = new Typeface(SANS, NORMAL, 0);
            t.font = t.load(BitmapFactory.readAll(in));
            if (t.font != 0) return t;
        } catch (java.io.IOException e) {}
        throw new RuntimeException("Font asset not found " + path);
    }

    /** Released with this object. 0 if the data is not a font. */
    private native long load(byte[] data);
}
