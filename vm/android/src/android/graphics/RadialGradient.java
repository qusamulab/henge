package android.graphics;

public class RadialGradient extends Shader {
    public RadialGradient(float x, float y, float radius, int[] colors, float[] stops, TileMode tile) {
        if (radius <= 0) throw new IllegalArgumentException("radius must be > 0");
        x0 = x; y0 = y; this.radius = radius;
        setStops(colors, stops);
    }
    public RadialGradient(float x, float y, float radius, int center, int edge, TileMode tile) {
        this(x, y, radius, new int[] {center, edge}, null, tile);
    }
}
