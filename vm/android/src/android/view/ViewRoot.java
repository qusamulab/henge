package android.view;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.os.SystemClock;

/**
 * The window of the running Activity. The host thread calls it once per turn of its loop to lay the views out, keep
 * the shown SurfaceView's surface in step with its view, and repaint the views into a bitmap that the host shows
 * above that surface.
 */
public final class ViewRoot {
    /** The host's layers, bottom first. The GLES surface is below both. */
    static final int PLANE_SURFACE = 0, PLANE_WINDOW = 1;
    private static final int WINDOW_BACKGROUND = 0xfffafafa; // Android's light theme
    private static final int FRAME_MS = 15;

    // One window per process, so views need no way to reach their root. Any thread may set them.
    private static volatile boolean layoutRequested = true, dirty = true;

    public final ViewGroup decor;
    private int width, height, background = WINDOW_BACKGROUND;
    private SurfaceView surface;
    private int surfaceX, surfaceY, surfaceWidth, surfaceHeight;
    private Bitmap bitmap;
    private boolean shown;
    private long drawnAt;

    public ViewRoot(ViewGroup decor) { this.decor = decor; }

    public static void invalidate() { dirty = true; }
    static void requestLayout() { layoutRequested = dirty = true; }
    public void setBackgroundColor(int color) { background = color; dirty = true; }

    static void present(int plane, Bitmap b) {
        if (b == null) show(plane, null, 0, 0); else b.henge_present(plane);
    }
    /** Shows premultiplied ARGB pixels; null hides the plane. The caller may reuse them afterwards. */
    public static native void show(int plane, int[] pixels, int width, int height);
    /** Whether the host shows planes at all. */
    private static native boolean canShow();
    /** Moves the surface (GLES and PLANE_SURFACE) within the window. */
    private static native void placeSurface(int x, int y, int width, int height);

    public void resize(int w, int h) {
        width = w;
        height = h;
        requestLayout();
        update();
    }

    /** Applies layout requests and creates, moves or destroys the surface to match. */
    public void update() {
        if (!layoutRequested && !dirty || width <= 0 || height <= 0) return;
        if (layoutRequested) {
            layoutRequested = false;
            decor.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY));
            decor.layout(0, 0, width, height);
            if (!decor.isAttachedToWindow()) decor.henge_setAttached(true);
        }
        SurfaceView next = decor.henge_surfaceView();
        if (next != null && (next.getWidth() <= 0 || next.getHeight() <= 0)) next = null;
        if (next != surface) destroySurface();
        if (next == null) return;
        int[] at = new int[2];
        next.getLocationInWindow(at);
        int w = next.getWidth(), h = next.getHeight();
        boolean created = surface == null, resized = created || w != surfaceWidth || h != surfaceHeight;
        if (resized || at[0] != surfaceX || at[1] != surfaceY) placeSurface(surfaceX = at[0], surfaceY = at[1], surfaceWidth = w, surfaceHeight = h);
        if (resized) next.henge_setSurfaceSize(w, h);
        surface = next;
        if (created) next.henge_surfaceCreated();
        if (resized && surface == next) next.henge_surfaceChanged(w, h);
    }

    public void destroySurface() {
        SurfaceView old = surface;
        surface = null;
        if (old == null) return;
        old.henge_surfaceDestroyed();
        present(PLANE_SURFACE, null);
    }

    public void drawFrame() { if (surface != null) surface.henge_drawFrame(); }

    /** Repaints the whole window if a view was invalidated, at most once per display frame. */
    public void draw() {
        if (!dirty || width <= 0 || height <= 0 || !canShow()) return;
        long now = SystemClock.uptimeMillis();
        if (now - drawnAt < FRAME_MS) return;
        drawnAt = now;
        dirty = false;
        if (surface != null && !decor.henge_hasContent()) { // a full-screen game: keep the extra layer away
            if (shown) present(PLANE_WINDOW, null);
            shown = false;
            bitmap = null;
            return;
        }
        if (bitmap == null || bitmap.getWidth() != width || bitmap.getHeight() != height) bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        bitmap.eraseColor(background);
        decor.draw(new Canvas(bitmap));
        present(PLANE_WINDOW, bitmap);
        shown = true;
    }
}
