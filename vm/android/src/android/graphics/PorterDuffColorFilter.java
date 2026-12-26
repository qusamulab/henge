package android.graphics;

/** Applies to bitmaps. */
public class PorterDuffColorFilter extends ColorFilter {
    public PorterDuffColorFilter(int color, PorterDuff.Mode m) { this.color = color; mode = m.ordinal(); }
}
