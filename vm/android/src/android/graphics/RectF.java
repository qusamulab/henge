package android.graphics;

public class RectF {
    public float left, top, right, bottom;

    public RectF() {}
    public RectF(float l, float t, float r, float b) { set(l, t, r, b); }
    public RectF(RectF r) { if (r != null) set(r); }
    public RectF(Rect r) { if (r != null) set(r); }

    public void set(float l, float t, float r, float b) { left = l; top = t; right = r; bottom = b; }
    public void set(RectF r) { set(r.left, r.top, r.right, r.bottom); }
    public void set(Rect r) { set(r.left, r.top, r.right, r.bottom); }
    public void setEmpty() { set(0, 0, 0, 0); }
    public final boolean isEmpty() { return left >= right || top >= bottom; }
    public final float width() { return right - left; }
    public final float height() { return bottom - top; }
    public final float centerX() { return (left + right) * 0.5f; }
    public final float centerY() { return (top + bottom) * 0.5f; }
    public void offset(float dx, float dy) { set(left + dx, top + dy, right + dx, bottom + dy); }
    public void offsetTo(float l, float t) { set(l, t, l + width(), t + height()); }
    public void inset(float dx, float dy) { set(left + dx, top + dy, right - dx, bottom - dy); }
    public boolean contains(float x, float y) { return !isEmpty() && x >= left && x < right && y >= top && y < bottom; }
    public boolean contains(float l, float t, float r, float b) { return !isEmpty() && left <= l && top <= t && right >= r && bottom >= b; }
    public boolean contains(RectF r) { return contains(r.left, r.top, r.right, r.bottom); }
    public boolean intersects(float l, float t, float r, float b) { return left < r && l < right && top < b && t < bottom; }
    public static boolean intersects(RectF a, RectF b) { return a.intersects(b.left, b.top, b.right, b.bottom); }
    public boolean intersect(float l, float t, float r, float b) {
        if (!intersects(l, t, r, b)) return false;
        set(Math.max(left, l), Math.max(top, t), Math.min(right, r), Math.min(bottom, b));
        return true;
    }
    public boolean intersect(RectF r) { return intersect(r.left, r.top, r.right, r.bottom); }
    public void union(float l, float t, float r, float b) {
        if (l >= r || t >= b) return;
        if (isEmpty()) set(l, t, r, b);
        else set(Math.min(left, l), Math.min(top, t), Math.max(right, r), Math.max(bottom, b));
    }
    public void union(RectF r) { union(r.left, r.top, r.right, r.bottom); }
    public void round(Rect r) { r.set(Math.round(left), Math.round(top), Math.round(right), Math.round(bottom)); }
    public void roundOut(Rect r) {
        r.set((int) Math.floor(left), (int) Math.floor(top), (int) Math.ceil(right), (int) Math.ceil(bottom));
    }
    public boolean equals(Object o) {
        if (!(o instanceof RectF)) return false;
        RectF r = (RectF) o;
        return left == r.left && top == r.top && right == r.right && bottom == r.bottom;
    }
    public int hashCode() { return 31 * (31 * (31 * (int) left + (int) top) + (int) right) + (int) bottom; }
    public String toString() { return "RectF(" + left + ", " + top + ", " + right + ", " + bottom + ")"; }
}
