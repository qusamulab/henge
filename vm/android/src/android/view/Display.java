package android.view;

import android.content.res.Resources;
import android.graphics.Point;
import android.util.DisplayMetrics;

/** The window covers it, in its current orientation. */
public final class Display {
    public static final int DEFAULT_DISPLAY = 0;

    Display() {}
    public int getDisplayId() { return DEFAULT_DISPLAY; }
    public int getWidth() { return Resources.getSystem().getDisplayMetrics().widthPixels; }
    public int getHeight() { return Resources.getSystem().getDisplayMetrics().heightPixels; }
    public void getSize(Point out) { out.set(getWidth(), getHeight()); }
    public void getRealSize(Point out) { getSize(out); }
    public void getMetrics(DisplayMetrics out) { out.setTo(Resources.getSystem().getDisplayMetrics()); }
    public void getRealMetrics(DisplayMetrics out) { getMetrics(out); }
    public float getRefreshRate() { return 60; }
    public int getRotation() { return 0; }
}
