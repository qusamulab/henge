package android.graphics;

public class Shader {
    /** Gradients always clamp. */
    public enum TileMode { CLAMP, REPEAT, MIRROR, DECAL }

    float x0, y0, x1, y1, radius; // radius > 0: a radial gradient around x0, y0
    int[] colors;
    float[] positions; // null: evenly spread

    void setStops(int[] c, float[] p) {
        if (c.length < 2) throw new IllegalArgumentException("needs >= 2 number of colors");
        if (p != null && p.length != c.length) throw new IllegalArgumentException("color and position arrays must be of equal length");
        colors = c;
        positions = p;
    }
}
