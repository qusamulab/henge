package android.content.res;

import java.util.Locale;

public final class Configuration {
    public static final int ORIENTATION_UNDEFINED = 0, ORIENTATION_PORTRAIT = 1, ORIENTATION_LANDSCAPE = 2;
    public int orientation, screenWidthDp, screenHeightDp, smallestScreenWidthDp, densityDpi;
    public float fontScale = 1;
    public Locale locale = Locale.getDefault();

    void set(int width, int height, float density) {
        orientation = width > height ? ORIENTATION_LANDSCAPE : ORIENTATION_PORTRAIT;
        screenWidthDp = (int) (width / density);
        screenHeightDp = (int) (height / density);
        smallestScreenWidthDp = Math.min(screenWidthDp, screenHeightDp);
        densityDpi = (int) (160 * density);
    }
}
