package android.graphics;

public class PointF {
    public float x, y;

    public PointF() {}
    public PointF(float x, float y) { this.x = x; this.y = y; }
    public PointF(Point p) { x = p.x; y = p.y; }
    public final void set(float x, float y) { this.x = x; this.y = y; }
    public final void set(PointF p) { x = p.x; y = p.y; }
    public final void negate() { x = -x; y = -y; }
    public final void offset(float dx, float dy) { x += dx; y += dy; }
    public final boolean equals(float x, float y) { return this.x == x && this.y == y; }
    public boolean equals(Object o) { return o instanceof PointF && equals(((PointF) o).x, ((PointF) o).y); }
    public int hashCode() { return 31 * Float.floatToIntBits(x) + Float.floatToIntBits(y); }
    public final float length() { return length(x, y); }
    public static float length(float x, float y) { return (float) Math.sqrt(x * x + y * y); }
    public String toString() { return "PointF(" + x + ", " + y + ")"; }
}
