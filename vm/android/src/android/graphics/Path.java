package android.graphics;

/** A list of segments; Canvas turns it into a native path each time it draws or clips with it. */
public class Path {
    public enum FillType { WINDING, EVEN_ODD, INVERSE_WINDING, INVERSE_EVEN_ODD }
    public enum Direction { CW, CCW }

    static final byte MOVE = 0, LINE = 1, QUAD = 2, CUBIC = 3, CLOSE = 4;
    private static final float ARC = 0.5522848f; // control point distance for a quarter circle of radius 1

    byte[] verbs = new byte[16];
    float[] points = new float[64];
    int verbCount, pointCount; // pointCount counts floats
    boolean evenOdd;
    private FillType fillType = FillType.WINDING;
    private float startX, startY, lastX, lastY;

    public Path() {}
    public Path(Path src) { if (src != null) set(src); }

    public void set(Path src) {
        verbs = copy(src.verbs);
        points = new float[src.points.length];
        System.arraycopy(src.points, 0, points, 0, src.pointCount);
        verbCount = src.verbCount; pointCount = src.pointCount;
        startX = src.startX; startY = src.startY; lastX = src.lastX; lastY = src.lastY;
        setFillType(src.fillType);
    }
    private static byte[] copy(byte[] a) { byte[] c = new byte[a.length]; System.arraycopy(a, 0, c, 0, a.length); return c; }

    public void reset() { rewind(); setFillType(FillType.WINDING); }
    public void rewind() { verbCount = pointCount = 0; startX = startY = lastX = lastY = 0; }
    public boolean isEmpty() { return verbCount == 0; }
    public FillType getFillType() { return fillType; }
    public void setFillType(FillType t) { fillType = t; evenOdd = t == FillType.EVEN_ODD || t == FillType.INVERSE_EVEN_ODD; }

    private void verb(byte v, int floats) {
        if (verbCount == verbs.length) { byte[] n = new byte[verbCount * 2]; System.arraycopy(verbs, 0, n, 0, verbCount); verbs = n; }
        if (pointCount + floats > points.length) { float[] n = new float[points.length * 2]; System.arraycopy(points, 0, n, 0, pointCount); points = n; }
        verbs[verbCount++] = v;
    }
    private void point(float x, float y) { points[pointCount++] = lastX = x; points[pointCount++] = lastY = y; }
    /** Drawing without a moveTo starts at the last contour's start. */
    private void begin() { if (verbCount == 0 || verbs[verbCount - 1] == CLOSE) moveTo(startX, startY); }

    public void moveTo(float x, float y) { verb(MOVE, 2); point(x, y); startX = x; startY = y; }
    public void lineTo(float x, float y) { begin(); verb(LINE, 2); point(x, y); }
    public void quadTo(float x1, float y1, float x2, float y2) { begin(); verb(QUAD, 4); point(x1, y1); point(x2, y2); }
    public void cubicTo(float x1, float y1, float x2, float y2, float x3, float y3) { begin(); verb(CUBIC, 6); point(x1, y1); point(x2, y2); point(x3, y3); }
    public void rMoveTo(float dx, float dy) { moveTo(lastX + dx, lastY + dy); }
    public void rLineTo(float dx, float dy) { lineTo(lastX + dx, lastY + dy); }
    public void rQuadTo(float dx1, float dy1, float dx2, float dy2) { quadTo(lastX + dx1, lastY + dy1, lastX + dx2, lastY + dy2); }
    public void rCubicTo(float x1, float y1, float x2, float y2, float x3, float y3) {
        cubicTo(lastX + x1, lastY + y1, lastX + x2, lastY + y2, lastX + x3, lastY + y3);
    }
    public void close() {
        if (verbCount == 0 || verbs[verbCount - 1] == CLOSE) return;
        verb(CLOSE, 0);
        lastX = startX;
        lastY = startY;
    }
    public void setLastPoint(float x, float y) {
        if (pointCount == 0) { moveTo(x, y); return; }
        points[pointCount - 2] = lastX = x;
        points[pointCount - 1] = lastY = y;
    }

    public void arcTo(RectF oval, float start, float sweep) { arcTo(oval, start, sweep, false); }
    public void arcTo(float l, float t, float r, float b, float start, float sweep, boolean forceMoveTo) { arcTo(new RectF(l, t, r, b), start, sweep, forceMoveTo); }
    public void arcTo(RectF oval, float start, float sweep, boolean forceMoveTo) { arc(oval, start, sweep, forceMoveTo || verbCount == 0); }
    private void arc(RectF oval, float start, float sweep, boolean move) {
        float cx = oval.centerX(), cy = oval.centerY(), rx = oval.width() / 2, ry = oval.height() / 2;
        sweep = Math.max(-360, Math.min(360, sweep));
        double a = Math.toRadians(start);
        float x = cx + rx * (float) Math.cos(a), y = cy + ry * (float) Math.sin(a);
        if (move) moveTo(x, y); else lineTo(x, y);
        int n = (int) Math.ceil(Math.abs(sweep) / 90);
        if (n == 0) return;
        double step = Math.toRadians(sweep) / n, k = 4.0 / 3 * Math.tan(step / 4);
        for (int i = 0; i < n; i++, a += step) {
            double c0 = Math.cos(a), s0 = Math.sin(a), c1 = Math.cos(a + step), s1 = Math.sin(a + step);
            cubicTo(cx + rx * (float) (c0 - k * s0), cy + ry * (float) (s0 + k * c0),
                    cx + rx * (float) (c1 + k * s1), cy + ry * (float) (s1 - k * c1), cx + rx * (float) c1, cy + ry * (float) s1);
        }
    }

    public void addArc(RectF oval, float start, float sweep) { arc(oval, start, sweep, true); }
    public void addArc(float l, float t, float r, float b, float start, float sweep) { addArc(new RectF(l, t, r, b), start, sweep); }
    public void addRect(RectF r, Direction d) { addRect(r.left, r.top, r.right, r.bottom, d); }
    public void addRect(float l, float t, float r, float b, Direction d) {
        moveTo(l, t);
        if (d == Direction.CCW) { lineTo(l, b); lineTo(r, b); lineTo(r, t); }
        else { lineTo(r, t); lineTo(r, b); lineTo(l, b); }
        close();
    }
    public void addOval(RectF r, Direction d) { arc(r, 0, d == Direction.CCW ? -360 : 360, true); close(); }
    public void addOval(float l, float t, float r, float b, Direction d) { addOval(new RectF(l, t, r, b), d); }
    public void addCircle(float x, float y, float radius, Direction d) { addOval(new RectF(x - radius, y - radius, x + radius, y + radius), d); }
    public void addRoundRect(RectF r, float rx, float ry, Direction d) { addRoundRect(r, new float[] {rx, ry, rx, ry, rx, ry, rx, ry}, d); }
    public void addRoundRect(float l, float t, float r, float b, float rx, float ry, Direction d) { addRoundRect(new RectF(l, t, r, b), rx, ry, d); }
    /** Radii: x and y for the top-left, top-right, bottom-right and bottom-left corners. */
    public void addRoundRect(RectF rect, float[] radii, Direction d) {
        float l = rect.left, t = rect.top, r = rect.right, b = rect.bottom, w = r - l, h = b - t, s = 1;
        float[] q = new float[8];
        for (int i = 0; i < 8; i++) q[i] = Math.max(0, radii[i]);
        if (q[0] + q[2] > w) s = Math.min(s, w / (q[0] + q[2]));
        if (q[4] + q[6] > w) s = Math.min(s, w / (q[4] + q[6]));
        if (q[1] + q[7] > h) s = Math.min(s, h / (q[1] + q[7]));
        if (q[3] + q[5] > h) s = Math.min(s, h / (q[3] + q[5]));
        for (int i = 0; i < 8; i++) q[i] *= s;
        float k = 1 - ARC;
        if (d == Direction.CCW) {
            moveTo(l, t + q[1]);
            lineTo(l, b - q[7]); cubicTo(l, b - q[7] * k, l + q[6] * k, b, l + q[6], b);
            lineTo(r - q[4], b); cubicTo(r - q[4] * k, b, r, b - q[5] * k, r, b - q[5]);
            lineTo(r, t + q[3]); cubicTo(r, t + q[3] * k, r - q[2] * k, t, r - q[2], t);
            lineTo(l + q[0], t); cubicTo(l + q[0] * k, t, l, t + q[1] * k, l, t + q[1]);
        } else {
            moveTo(l + q[0], t);
            lineTo(r - q[2], t); cubicTo(r - q[2] * k, t, r, t + q[3] * k, r, t + q[3]);
            lineTo(r, b - q[5]); cubicTo(r, b - q[5] * k, r - q[4] * k, b, r - q[4], b);
            lineTo(l + q[6], b); cubicTo(l + q[6] * k, b, l, b - q[7] * k, l, b - q[7]);
            lineTo(l, t + q[1]); cubicTo(l, t + q[1] * k, l + q[0] * k, t, l + q[0], t);
        }
        close();
    }
    public void addPath(Path src) { addPath(src, new Matrix()); }
    public void addPath(Path src, float dx, float dy) { Matrix m = new Matrix(); m.setTranslate(dx, dy); addPath(src, m); }
    public void addPath(Path src, Matrix m) {
        float[] p = new float[src.pointCount];
        m.mapPoints(p, 0, src.points, 0, src.pointCount / 2);
        int n = src.verbCount;
        for (int i = 0, at = 0; i < n; i++) {
            switch (src.verbs[i]) {
            case MOVE: moveTo(p[at], p[at + 1]); at += 2; break;
            case LINE: lineTo(p[at], p[at + 1]); at += 2; break;
            case QUAD: quadTo(p[at], p[at + 1], p[at + 2], p[at + 3]); at += 4; break;
            case CUBIC: cubicTo(p[at], p[at + 1], p[at + 2], p[at + 3], p[at + 4], p[at + 5]); at += 6; break;
            default: close();
            }
        }
    }

    public void transform(Matrix m) { transform(m, null); }
    public void transform(Matrix m, Path dst) {
        if (dst == null) dst = this;
        else dst.set(this);
        m.mapPoints(dst.points, 0, dst.points, 0, dst.pointCount / 2);
        float[] ends = {startX, startY, lastX, lastY};
        m.mapPoints(ends);
        dst.startX = ends[0]; dst.startY = ends[1]; dst.lastX = ends[2]; dst.lastY = ends[3];
    }
    public void offset(float dx, float dy) { Matrix m = new Matrix(); m.setTranslate(dx, dy); transform(m); }
    /** Of all points, including control points. */
    public void computeBounds(RectF bounds, boolean exact) {
        bounds.setEmpty();
        for (int i = 0; i < pointCount; i += 2) {
            float x = points[i], y = points[i + 1];
            if (i == 0) bounds.set(x, y, x, y);
            else bounds.set(Math.min(bounds.left, x), Math.min(bounds.top, y), Math.max(bounds.right, x), Math.max(bounds.bottom, y));
        }
    }
}
