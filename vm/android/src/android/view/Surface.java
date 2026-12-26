package android.view;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Rect;

/**
 * Stands for the part of the host's window its SurfaceView covers. While it is valid, ANativeWindow_fromSurface and
 * eglCreateWindowSurface turn it into a native window, and lockCanvas draws on it with a Canvas.
 */
public final class Surface {
    volatile boolean valid;
    int width, height;
    private Bitmap bitmap;
    private Canvas locked;

    Surface() {}
    public boolean isValid() { return valid; }
    public void release() {}

    /** The surface of a Surface, SurfaceView or SurfaceHolder; null for anything else. */
    public static Surface henge_of(Object window) {
        return window instanceof Surface ? (Surface) window : window instanceof SurfaceHolder ? ((SurfaceHolder) window).getSurface()
            : window instanceof SurfaceView ? ((SurfaceView) window).getHolder().getSurface() : null;
    }

    /** Null without a valid surface. What was drawn before is still there. */
    Canvas lock() {
        synchronized (this) {
            while (locked != null)
                try { wait(); } catch (InterruptedException e) { Thread.currentThread().interrupt(); return null; }
            if (!valid || width <= 0 || height <= 0) return null;
            if (bitmap == null || bitmap.getWidth() != width || bitmap.getHeight() != height)
                bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.RGB_565);
            return locked = new Canvas(bitmap);
        }
    }
    public Canvas lockCanvas(Rect dirty) {
        Canvas c = lock();
        if (c == null) throw new IllegalArgumentException("the surface is not valid");
        if (dirty != null) c.clipRect(dirty);
        return c;
    }
    public Canvas lockHardwareCanvas() { return lockCanvas(null); }
    public void unlockCanvasAndPost(Canvas c) {
        if (c == null || c != locked) throw new IllegalArgumentException("canvas object must be the same instance that was previously returned by lockCanvas");
        ViewRoot.present(ViewRoot.PLANE_SURFACE, bitmap);
        synchronized (this) {
            locked = null;
            notifyAll();
        }
    }
}
