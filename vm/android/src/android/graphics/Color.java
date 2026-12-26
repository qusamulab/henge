package android.graphics;

public class Color {
    public static final int BLACK = 0xFF000000, DKGRAY = 0xFF444444, GRAY = 0xFF888888, LTGRAY = 0xFFCCCCCC, WHITE = 0xFFFFFFFF,
        RED = 0xFFFF0000, GREEN = 0xFF00FF00, BLUE = 0xFF0000FF, YELLOW = 0xFFFFFF00, CYAN = 0xFF00FFFF, MAGENTA = 0xFFFF00FF, TRANSPARENT = 0;

    private static final String[] NAMES = {"black", "darkgray", "darkgrey", "gray", "grey", "lightgray", "lightgrey", "white", "red", "green",
        "blue", "yellow", "cyan", "aqua", "magenta", "fuchsia", "lime", "maroon", "navy", "olive", "purple", "silver", "teal"};
    private static final int[] VALUES = {BLACK, DKGRAY, DKGRAY, GRAY, GRAY, LTGRAY, LTGRAY, WHITE, RED, GREEN,
        BLUE, YELLOW, CYAN, CYAN, MAGENTA, MAGENTA, GREEN, 0xFF800000, 0xFF000080, 0xFF808000, 0xFF800080, 0xFFC0C0C0, 0xFF008080};

    public static int alpha(int c) { return c >>> 24; }
    public static int red(int c) { return c >> 16 & 0xff; }
    public static int green(int c) { return c >> 8 & 0xff; }
    public static int blue(int c) { return c & 0xff; }
    public static int rgb(int r, int g, int b) { return 0xff000000 | r << 16 | g << 8 | b; }
    public static int argb(int a, int r, int g, int b) { return a << 24 | r << 16 | g << 8 | b; }
    public static int rgb(float r, float g, float b) { return argb(1f, r, g, b); }
    public static int argb(float a, float r, float g, float b) {
        return (int) (a * 255 + 0.5f) << 24 | (int) (r * 255 + 0.5f) << 16 | (int) (g * 255 + 0.5f) << 8 | (int) (b * 255 + 0.5f);
    }

    public static int parseColor(String s) {
        if (s.length() == 7 && s.charAt(0) == '#') return 0xff000000 | (int) Long.parseLong(s.substring(1), 16);
        if (s.length() == 9 && s.charAt(0) == '#') return (int) Long.parseLong(s.substring(1), 16);
        for (int i = 0; i < NAMES.length; i++) if (NAMES[i].equals(s.toLowerCase())) return VALUES[i];
        throw new IllegalArgumentException("Unknown color");
    }

    public static void colorToHSV(int color, float[] hsv) { RGBToHSV(red(color), green(color), blue(color), hsv); }
    public static void RGBToHSV(int r, int g, int b, float[] hsv) {
        int max = Math.max(r, Math.max(g, b)), min = Math.min(r, Math.min(g, b)), range = max - min;
        hsv[2] = max / 255f;
        hsv[1] = max == 0 ? 0 : (float) range / max;
        if (range == 0) hsv[0] = 0;
        else {
            float h = max == r ? (float) (g - b) / range : max == g ? 2 + (float) (b - r) / range : 4 + (float) (r - g) / range;
            hsv[0] = h < 0 ? h * 60 + 360 : h * 60;
        }
    }
    public static int HSVToColor(float[] hsv) { return HSVToColor(255, hsv); }
    public static int HSVToColor(int alpha, float[] hsv) {
        float h = hsv[0] >= 360 || hsv[0] < 0 ? 0 : hsv[0] / 60, s = Math.max(0, Math.min(1, hsv[1])), v = Math.max(0, Math.min(1, hsv[2]));
        int sector = (int) h;
        float f = h - sector, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)), r, g, b;
        switch (sector) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q;
        }
        return argb(alpha, (int) (r * 255 + 0.5f), (int) (g * 255 + 0.5f), (int) (b * 255 + 0.5f));
    }
}
