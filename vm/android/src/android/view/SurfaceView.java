package android.view;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffXfermode;
import android.graphics.Rect;
import java.util.ArrayList;

/** ViewRoot shows the first one in the window, below all other views, and calls its holder's callbacks on the main thread. */
public class SurfaceView extends View {
    private static final int RGBA_8888 = 1;

    private final ArrayList<SurfaceHolder.Callback> callbacks = new ArrayList<SurfaceHolder.Callback>();
    private final Surface surface = new Surface();
    private boolean creating;
    private final SurfaceHolder holder = new SurfaceHolder() {
        public void addCallback(Callback c) { synchronized (callbacks) { if (!callbacks.contains(c)) callbacks.add(c); } }
        public void removeCallback(Callback c) { synchronized (callbacks) { callbacks.remove(c); } }
        public Surface getSurface() { return surface; }
        public Rect getSurfaceFrame() { return new Rect(0, 0, surface.width, surface.height); }
        public Canvas lockCanvas() { return surface.lock(); }
        public Canvas lockCanvas(Rect dirty) {
            Canvas c = surface.lock();
            if (c != null && dirty != null) c.clipRect(dirty);
            return c;
        }
        public Canvas lockHardwareCanvas() { return surface.lock(); }
        public void unlockCanvasAndPost(Canvas c) { surface.unlockCanvasAndPost(c); }
        public boolean isCreating() { return creating; }
        public void setType(int type) {}
        public void setFormat(int format) {}
        public void setFixedSize(int width, int height) {}
        public void setSizeFromLayout() {}
        public void setKeepScreenOn(boolean on) {}
    };

    public SurfaceView() {}
    public SurfaceView(Context c) { super(c); }
    public SurfaceView(Context c, android.util.AttributeSet attrs) { super(c); }
    public SurfaceView(Context c, android.util.AttributeSet attrs, int style) { super(c); }

    public SurfaceHolder getHolder() { return holder; }
    public void setZOrderOnTop(boolean on) {}
    public void setZOrderMediaOverlay(boolean on) {}
    public void setSecure(boolean on) {}

    /** Cuts the hole the surface shows through. */
    public void draw(Canvas c) {
        Paint clear = new Paint();
        clear.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.CLEAR));
        c.drawRect(0, 0, getWidth(), getHeight(), clear);
        super.draw(c);
    }

    /** A copy: callbacks may add or remove callbacks. */
    private SurfaceHolder.Callback[] callbacks() {
        synchronized (callbacks) { return callbacks.toArray(new SurfaceHolder.Callback[callbacks.size()]); }
    }

    // host side
    SurfaceView henge_surfaceView() { return this; }
    boolean henge_hasContent() { return getBackground() != null; }
    void henge_setSurfaceSize(int w, int h) { surface.width = w; surface.height = h; }
    protected void henge_surfaceCreated() {
        surface.valid = creating = true;
        for (SurfaceHolder.Callback c : callbacks()) c.surfaceCreated(holder);
        creating = false;
    }
    protected void henge_surfaceChanged(int w, int h) {
        for (SurfaceHolder.Callback c : callbacks()) {
            c.surfaceChanged(holder, RGBA_8888, w, h);
            if (c instanceof SurfaceHolder.Callback2) ((SurfaceHolder.Callback2) c).surfaceRedrawNeeded(holder);
        }
    }
    /** The surface is still usable during the callbacks. */
    protected void henge_surfaceDestroyed() {
        for (SurfaceHolder.Callback c : callbacks()) c.surfaceDestroyed(holder);
        surface.valid = false;
    }
    /** One frame of a view that draws from the main loop (GLSurfaceView). */
    protected void henge_drawFrame() {}
}
