package android.view;

public interface SurfaceHolder {
    interface Callback {
        void surfaceCreated(SurfaceHolder holder);
        void surfaceChanged(SurfaceHolder holder, int format, int width, int height);
        void surfaceDestroyed(SurfaceHolder holder);
    }
    interface Callback2 extends Callback {
        void surfaceRedrawNeeded(SurfaceHolder holder);
    }

    int SURFACE_TYPE_NORMAL = 0, SURFACE_TYPE_GPU = 2, SURFACE_TYPE_PUSH_BUFFERS = 3;

    void addCallback(Callback c);
    void removeCallback(Callback c);
    Surface getSurface();
    android.graphics.Rect getSurfaceFrame();
    android.graphics.Canvas lockCanvas();
    android.graphics.Canvas lockCanvas(android.graphics.Rect dirty);
    android.graphics.Canvas lockHardwareCanvas();
    void unlockCanvasAndPost(android.graphics.Canvas canvas);
    boolean isCreating();
    void setType(int type);
    void setFormat(int format);
    /** Ignored: the surface always has its view's size. */
    void setFixedSize(int width, int height);
    void setSizeFromLayout();
    void setKeepScreenOn(boolean on);
}
