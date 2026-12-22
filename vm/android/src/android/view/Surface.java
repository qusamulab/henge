package android.view;

/** Stands for the host's window; ANativeWindow_fromSurface turns it into one while it is valid. */
public final class Surface {
    boolean valid;

    Surface() {}
    public boolean isValid() { return valid; }
    public void release() {}
}
