package android.graphics;

public class Point {
    public int x, y;

    public Point() {}
    public Point(int x, int y) { this.x = x; this.y = y; }
    public Point(Point p) { x = p.x; y = p.y; }
    public void set(int x, int y) { this.x = x; this.y = y; }
    public final void negate() { x = -x; y = -y; }
    public final void offset(int dx, int dy) { x += dx; y += dy; }
    public final boolean equals(int x, int y) { return this.x == x && this.y == y; }
    public boolean equals(Object o) { return o instanceof Point && equals(((Point) o).x, ((Point) o).y); }
    public int hashCode() { return 31 * x + y; }
    public String toString() { return "Point(" + x + ", " + y + ")"; }
}
