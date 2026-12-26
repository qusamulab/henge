package android.graphics;

/** Row-major 3x3. Canvas only applies its affine part. */
public class Matrix {
    public static final int MSCALE_X = 0, MSKEW_X = 1, MTRANS_X = 2, MSKEW_Y = 3, MSCALE_Y = 4, MTRANS_Y = 5, MPERSP_0 = 6, MPERSP_1 = 7, MPERSP_2 = 8;

    final float[] m = new float[9];

    public Matrix() { reset(); }
    public Matrix(Matrix src) { set(src); }

    private void affine(float sx, float kx, float tx, float ky, float sy, float ty) {
        m[0] = sx; m[1] = kx; m[2] = tx;
        m[3] = ky; m[4] = sy; m[5] = ty;
        m[6] = m[7] = 0; m[8] = 1;
    }
    private static void multiply(float[] out, float[] a, float[] b) {
        float[] r = new float[9];
        for (int i = 0; i < 9; i += 3)
            for (int j = 0; j < 3; j++) r[i + j] = a[i] * b[j] + a[i + 1] * b[j + 3] + a[i + 2] * b[j + 6];
        System.arraycopy(r, 0, out, 0, 9);
    }

    public void reset() { affine(1, 0, 0, 0, 1, 0); }
    public void set(Matrix src) { if (src == null) reset(); else System.arraycopy(src.m, 0, m, 0, 9); }
    public void getValues(float[] values) { System.arraycopy(m, 0, values, 0, 9); }
    public void setValues(float[] values) { System.arraycopy(values, 0, m, 0, 9); }
    public boolean isIdentity() { return equals(new Matrix()); }
    public boolean isAffine() { return m[6] == 0 && m[7] == 0 && m[8] == 1; }
    public boolean equals(Object o) {
        if (!(o instanceof Matrix)) return false;
        for (int i = 0; i < 9; i++) if (m[i] != ((Matrix) o).m[i]) return false;
        return true;
    }
    public int hashCode() { return 44; }

    public void setTranslate(float dx, float dy) { affine(1, 0, dx, 0, 1, dy); }
    public void setScale(float sx, float sy) { affine(sx, 0, 0, 0, sy, 0); }
    public void setScale(float sx, float sy, float px, float py) { affine(sx, 0, px - sx * px, 0, sy, py - sy * py); }
    public void setRotate(float degrees) { setRotate(degrees, 0, 0); }
    public void setRotate(float degrees, float px, float py) {
        double a = Math.toRadians(degrees);
        setSinCos((float) Math.sin(a), (float) Math.cos(a), px, py);
    }
    public void setSinCos(float sin, float cos) { setSinCos(sin, cos, 0, 0); }
    public void setSinCos(float sin, float cos, float px, float py) {
        affine(cos, -sin, px - cos * px + sin * py, sin, cos, py - sin * px - cos * py);
    }
    public void setSkew(float kx, float ky) { affine(1, kx, 0, ky, 1, 0); }
    public void setSkew(float kx, float ky, float px, float py) { affine(1, kx, -kx * py, ky, 1, -ky * px); }
    public boolean setConcat(Matrix a, Matrix b) { multiply(m, a.m, b.m); return true; }

    public boolean preConcat(Matrix o) { return setConcat(this, o); }
    public boolean postConcat(Matrix o) { return setConcat(o, this); }
    public boolean preTranslate(float dx, float dy) { Matrix o = new Matrix(); o.setTranslate(dx, dy); return preConcat(o); }
    public boolean postTranslate(float dx, float dy) { Matrix o = new Matrix(); o.setTranslate(dx, dy); return postConcat(o); }
    public boolean preScale(float sx, float sy) { return preScale(sx, sy, 0, 0); }
    public boolean preScale(float sx, float sy, float px, float py) { Matrix o = new Matrix(); o.setScale(sx, sy, px, py); return preConcat(o); }
    public boolean postScale(float sx, float sy) { return postScale(sx, sy, 0, 0); }
    public boolean postScale(float sx, float sy, float px, float py) { Matrix o = new Matrix(); o.setScale(sx, sy, px, py); return postConcat(o); }
    public boolean preRotate(float degrees) { return preRotate(degrees, 0, 0); }
    public boolean preRotate(float degrees, float px, float py) { Matrix o = new Matrix(); o.setRotate(degrees, px, py); return preConcat(o); }
    public boolean postRotate(float degrees) { return postRotate(degrees, 0, 0); }
    public boolean postRotate(float degrees, float px, float py) { Matrix o = new Matrix(); o.setRotate(degrees, px, py); return postConcat(o); }
    public boolean preSkew(float kx, float ky) { Matrix o = new Matrix(); o.setSkew(kx, ky); return preConcat(o); }
    public boolean postSkew(float kx, float ky) { Matrix o = new Matrix(); o.setSkew(kx, ky); return postConcat(o); }

    public boolean invert(Matrix inverse) {
        float[] a = m;
        double c0 = (double) a[4] * a[8] - (double) a[5] * a[7], c1 = (double) a[5] * a[6] - (double) a[3] * a[8], c2 = (double) a[3] * a[7] - (double) a[4] * a[6];
        double d = a[0] * c0 + a[1] * c1 + a[2] * c2;
        if (d == 0) return false;
        if (inverse == null) return true;
        float[] r = {(float) (c0 / d), (float) (((double) a[2] * a[7] - (double) a[1] * a[8]) / d), (float) (((double) a[1] * a[5] - (double) a[2] * a[4]) / d),
            (float) (c1 / d), (float) (((double) a[0] * a[8] - (double) a[2] * a[6]) / d), (float) (((double) a[2] * a[3] - (double) a[0] * a[5]) / d),
            (float) (c2 / d), (float) (((double) a[1] * a[6] - (double) a[0] * a[7]) / d), (float) (((double) a[0] * a[4] - (double) a[1] * a[3]) / d)};
        inverse.setValues(r);
        return true;
    }

    public void mapPoints(float[] points) { mapPoints(points, 0, points, 0, points.length / 2); }
    public void mapPoints(float[] dst, float[] src) { mapPoints(dst, 0, src, 0, src.length / 2); }
    public void mapPoints(float[] dst, int dstIndex, float[] src, int srcIndex, int count) {
        for (int i = 0; i < count; i++) {
            float x = src[srcIndex + 2 * i], y = src[srcIndex + 2 * i + 1], w = m[6] * x + m[7] * y + m[8];
            if (w == 0) w = 1;
            dst[dstIndex + 2 * i] = (m[0] * x + m[1] * y + m[2]) / w;
            dst[dstIndex + 2 * i + 1] = (m[3] * x + m[4] * y + m[5]) / w;
        }
    }
    public boolean mapRect(RectF rect) { return mapRect(rect, rect); }
    public boolean mapRect(RectF dst, RectF src) {
        float[] p = {src.left, src.top, src.right, src.top, src.right, src.bottom, src.left, src.bottom};
        mapPoints(p);
        dst.set(Math.min(Math.min(p[0], p[2]), Math.min(p[4], p[6])), Math.min(Math.min(p[1], p[3]), Math.min(p[5], p[7])),
                Math.max(Math.max(p[0], p[2]), Math.max(p[4], p[6])), Math.max(Math.max(p[1], p[3]), Math.max(p[5], p[7])));
        return m[1] == 0 && m[3] == 0 || m[0] == 0 && m[4] == 0;
    }
}
