package android.content.res;

import android.util.DisplayMetrics;

/** The display and the assets. The APK's resource table is not read. */
public class Resources {
    public static class NotFoundException extends RuntimeException {
        public NotFoundException() {}
        public NotFoundException(String name) { super(name); }
    }

    private static final Resources INSTANCE = new Resources();
    private final DisplayMetrics metrics = new DisplayMetrics();
    private final Configuration configuration = new Configuration();

    private Resources() {}
    public static Resources getSystem() { return INSTANCE; }
    public DisplayMetrics getDisplayMetrics() { return metrics; }
    public Configuration getConfiguration() { return configuration; }
    public final AssetManager getAssets() { return new AssetManager(); }
    public int getIdentifier(String name, String type, String pkg) { return 0; }

    public void henge_setDisplay(int width, int height, float density) {
        metrics.henge_set(width, height, density);
        configuration.set(width, height, density);
    }
}
