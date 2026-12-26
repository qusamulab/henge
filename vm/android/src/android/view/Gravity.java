package android.view;

import android.graphics.Rect;

public class Gravity {
    public static final int NO_GRAVITY = 0, TOP = 0x30, BOTTOM = 0x50, LEFT = 0x03, RIGHT = 0x05, CENTER_VERTICAL = 0x10, FILL_VERTICAL = 0x70,
        CENTER_HORIZONTAL = 0x01, FILL_HORIZONTAL = 0x07, CENTER = 0x11, FILL = 0x77, START = 0x800003, END = 0x800005,
        HORIZONTAL_GRAVITY_MASK = 0x07, VERTICAL_GRAVITY_MASK = 0x70, RELATIVE_HORIZONTAL_GRAVITY_MASK = 0x800007;

    /** Where size goes between start and end: centered, at the end, or (else) at the start. */
    static int along(int start, int end, int size, boolean center, boolean atEnd) {
        return center ? start + (end - start - size) / 2 : atEnd ? end - size : start;
    }
    public static int henge_x(int gravity, int left, int right, int width) {
        int g = gravity & HORIZONTAL_GRAVITY_MASK;
        return along(left, right, width, g == CENTER_HORIZONTAL, g == RIGHT);
    }
    public static int henge_y(int gravity, int top, int bottom, int height) {
        int g = gravity & VERTICAL_GRAVITY_MASK;
        return along(top, bottom, height, g == CENTER_VERTICAL, g == BOTTOM);
    }
    public static void apply(int gravity, int w, int h, Rect container, Rect out) {
        int x = henge_x(gravity, container.left, container.right, w), y = henge_y(gravity, container.top, container.bottom, h);
        out.set(x, y, x + w, y + h);
        if ((gravity & HORIZONTAL_GRAVITY_MASK) == FILL_HORIZONTAL) { out.left = container.left; out.right = container.right; }
        if ((gravity & VERTICAL_GRAVITY_MASK) == FILL_VERTICAL) { out.top = container.top; out.bottom = container.bottom; }
    }
}
