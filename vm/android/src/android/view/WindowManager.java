package android.view;

public interface WindowManager extends ViewManager {
    class LayoutParams extends ViewGroup.LayoutParams {
        public static final int FLAG_FULLSCREEN = 0x400;
        public static final int FLAG_KEEP_SCREEN_ON = 0x80;
        public int flags;
        public LayoutParams() { super(MATCH_PARENT, MATCH_PARENT); }
    }

    Display getDefaultDisplay();
    void removeViewImmediate(View view);

    /** Only describes the display: there are no other windows. */
    final class Henge implements WindowManager {
        private static final Henge INSTANCE = new Henge();
        private final Display display = new Display();

        private Henge() {}
        public static Henge get() { return INSTANCE; }
        public Display getDefaultDisplay() { return display; }
        public void addView(View v, ViewGroup.LayoutParams p) { throw new UnsupportedOperationException("henge shows only the activity's window"); }
        public void removeView(View v) {}
        public void removeViewImmediate(View v) {}
    }
}
