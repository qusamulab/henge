package android.view;

import android.content.Context;
import java.util.ArrayList;

/** The host shows the first one in the content view, and calls its holder's callbacks on the main thread. */
public class SurfaceView extends View {
    private static final int RGBA_8888 = 1;

    private final ArrayList<SurfaceHolder.Callback> callbacks = new ArrayList<SurfaceHolder.Callback>();
    private final Surface surface = new Surface();
    private boolean creating;
    private final SurfaceHolder holder = new SurfaceHolder() {
        public void addCallback(Callback c) { synchronized (callbacks) { if (!callbacks.contains(c)) callbacks.add(c); } }
        public void removeCallback(Callback c) { synchronized (callbacks) { callbacks.remove(c); } }
        public Surface getSurface() { return surface; }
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

    public SurfaceHolder getHolder() { return holder; }
    public void setZOrderOnTop(boolean on) {}
    public void setZOrderMediaOverlay(boolean on) {}
    public void setSecure(boolean on) {}

    /** A copy: callbacks may add or remove callbacks. */
    private SurfaceHolder.Callback[] callbacks() {
        synchronized (callbacks) { return callbacks.toArray(new SurfaceHolder.Callback[callbacks.size()]); }
    }

    // host side
    public SurfaceView henge_surfaceView() { return this; }
    public void henge_surfaceCreated() {
        surface.valid = creating = true;
        for (SurfaceHolder.Callback c : callbacks()) c.surfaceCreated(holder);
        creating = false;
    }
    public void henge_surfaceChanged(int w, int h) {
        for (SurfaceHolder.Callback c : callbacks()) {
            c.surfaceChanged(holder, RGBA_8888, w, h);
            if (c instanceof SurfaceHolder.Callback2) ((SurfaceHolder.Callback2) c).surfaceRedrawNeeded(holder);
        }
    }
    /** The surface is still usable during the callbacks. */
    public void henge_surfaceDestroyed() {
        for (SurfaceHolder.Callback c : callbacks()) c.surfaceDestroyed(holder);
        surface.valid = false;
    }
}
