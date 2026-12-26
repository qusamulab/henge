package android.util;

public class DisplayMetrics {
    public static final int DENSITY_LOW = 120, DENSITY_MEDIUM = 160, DENSITY_HIGH = 240, DENSITY_XHIGH = 320, DENSITY_XXHIGH = 480,
        DENSITY_XXXHIGH = 640, DENSITY_DEFAULT = DENSITY_MEDIUM;
    public int widthPixels, heightPixels, densityDpi = DENSITY_DEFAULT;
    public float density = 1, scaledDensity = 1, xdpi = DENSITY_DEFAULT, ydpi = DENSITY_DEFAULT;

    public void setTo(DisplayMetrics m) { henge_set(m.widthPixels, m.heightPixels, m.density); }
    public void setToDefaults() { henge_set(0, 0, 1); }
    public void henge_set(int width, int height, float scale) {
        widthPixels = width;
        heightPixels = height;
        density = scaledDensity = scale;
        xdpi = ydpi = densityDpi = (int) (DENSITY_DEFAULT * scale);
    }
}
