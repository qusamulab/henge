package android.graphics;

import java.io.InputStream;

/** Decodes with ImageIO: PNG, JPEG, GIF, WebP, ... */
public class BitmapFactory {
    public static class Options {
        public boolean inJustDecodeBounds, inMutable, inScaled = true, inDither, inPurgeable, inInputShareable, inPreferQualityOverSpeed, inPremultiplied = true;
        public int inSampleSize, inDensity, inTargetDensity, inScreenDensity, outWidth, outHeight;
        public Bitmap.Config inPreferredConfig = Bitmap.Config.ARGB_8888, outConfig;
        public Bitmap inBitmap;
        public String outMimeType;
        public byte[] inTempStorage;
    }

    static byte[] readAll(InputStream in) throws java.io.IOException {
        byte[] data = new byte[1 << 16];
        int length = 0;
        for (int n; (n = in.read(data, length, data.length - length)) > 0; ) {
            length += n;
            if (length < data.length) continue;
            byte[] larger = new byte[length * 2];
            System.arraycopy(data, 0, larger, 0, length);
            data = larger;
        }
        byte[] exact = new byte[length];
        System.arraycopy(data, 0, exact, 0, length);
        return exact;
    }

    public static Bitmap decodeByteArray(byte[] data, int offset, int length) { return decodeByteArray(data, offset, length, null); }
    public static Bitmap decodeByteArray(byte[] data, int offset, int length, Options o) {
        if ((offset | length) < 0 || data.length < offset + length) throw new ArrayIndexOutOfBoundsException();
        int[] size = new int[2];
        int sample = o == null || o.inSampleSize < 1 ? 1 : o.inSampleSize;
        boolean boundsOnly = o != null && o.inJustDecodeBounds;
        int[] pixels = decode(data, offset, length, sample, boundsOnly, size);
        if (o != null) {
            o.outWidth = size[0] == 0 ? -1 : size[0];
            o.outHeight = size[1] == 0 ? -1 : size[1];
        }
        return pixels == null ? null : new Bitmap(pixels, size[0], size[1], o == null ? null : o.inPreferredConfig, o != null && o.inMutable);
    }
    public static Bitmap decodeStream(InputStream in) { return decodeStream(in, null, null); }
    public static Bitmap decodeStream(InputStream in, Rect padding, Options o) {
        if (in == null) return null;
        try {
            byte[] data = readAll(in);
            return decodeByteArray(data, 0, data.length, o);
        } catch (java.io.IOException e) {
            return null;
        }
    }

    /** Stores the (sampled) size; returns the pixels, or null if only the size was asked for or the data is no image. */
    private static native int[] decode(byte[] data, int offset, int length, int sample, boolean boundsOnly, int[] size);
}
