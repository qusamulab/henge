package android.opengl;

import android.graphics.Bitmap;

/** Bitmaps are always uploaded as RGBA bytes. */
public final class GLUtils {
    private GLUtils() {}

    public static int getInternalFormat(Bitmap b) { return GLES20.GL_RGBA; }
    public static int getType(Bitmap b) { return GLES20.GL_UNSIGNED_BYTE; }
    public static void texImage2D(int target, int level, Bitmap b, int border) { b.henge_texImage(target, level, 0, 0, false); }
    public static void texImage2D(int target, int level, int internalFormat, Bitmap b, int border) { texImage2D(target, level, b, border); }
    public static void texImage2D(int target, int level, int internalFormat, Bitmap b, int type, int border) { texImage2D(target, level, b, border); }
    public static void texSubImage2D(int target, int level, int x, int y, Bitmap b) { b.henge_texImage(target, level, x, y, true); }
    public static void texSubImage2D(int target, int level, int x, int y, Bitmap b, int format, int type) { texSubImage2D(target, level, x, y, b); }
    public static String getEGLErrorString(int error) { return "EGL error 0x" + Integer.toHexString(error); }
}
