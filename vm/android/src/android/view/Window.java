package android.view;

import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.widget.FrameLayout;

public class Window {
    public static final int FEATURE_NO_TITLE = 1, ID_ANDROID_CONTENT = 0x01020002;

    private final WindowManager.LayoutParams attributes = new WindowManager.LayoutParams();
    private final FrameLayout decor;
    private final ViewRoot root;

    public Window(android.content.Context c) {
        decor = new FrameLayout(c);
        decor.setId(ID_ANDROID_CONTENT);
        root = new ViewRoot(decor);
    }

    public ViewRoot henge_root() { return root; }
    public View getDecorView() { return decor; }
    public WindowManager getWindowManager() { return WindowManager.Henge.get(); }
    public final WindowManager.LayoutParams getAttributes() { return attributes; }
    public void setAttributes(WindowManager.LayoutParams a) {}
    public void setBackgroundDrawable(Drawable d) {
        if (d == null) root.setBackgroundColor(0);
        else if (d instanceof ColorDrawable) root.setBackgroundColor(((ColorDrawable) d).getColor());
        else decor.setBackground(d);
    }
    public boolean requestFeature(int f) { return true; }
    public void setFlags(int flags, int mask) {}
    public void addFlags(int flags) {}
    public void clearFlags(int flags) {}
    public void setFormat(int format) {}
    public void setLayout(int width, int height) {}
    public void setSoftInputMode(int mode) {}
    public void setStatusBarColor(int color) {}
    public void setNavigationBarColor(int color) {}
}
