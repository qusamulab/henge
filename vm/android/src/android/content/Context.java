package android.content;

import android.content.res.AssetManager;
import android.content.res.Resources;

public abstract class Context {
    public static final String AUDIO_SERVICE = "audio", INPUT_SERVICE = "input", WINDOW_SERVICE = "window";
    public String getPackageName() { return PackageInfo.name; }
    public Context getApplicationContext() { return this; }
    public Object getSystemService(String name) {
        if (INPUT_SERVICE.equals(name)) return android.hardware.input.InputManager.henge_get();
        if (WINDOW_SERVICE.equals(name)) return android.view.WindowManager.Henge.get();
        return null;
    }
    public Resources getResources() { return Resources.getSystem(); }
    public AssetManager getAssets() { return new AssetManager(); }
    public static class PackageInfo { public static String name = ""; }
}
