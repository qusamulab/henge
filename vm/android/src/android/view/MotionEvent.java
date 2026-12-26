package android.view;

/** The host fills in the public fields of one event per run and reuses it; obtain() copies. */
public final class MotionEvent extends InputEvent {
    public static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2, ACTION_CANCEL = 3, ACTION_OUTSIDE = 4,
        ACTION_POINTER_DOWN = 5, ACTION_POINTER_UP = 6, ACTION_HOVER_MOVE = 7, ACTION_SCROLL = 8, ACTION_MASK = 0xff,
        ACTION_POINTER_INDEX_MASK = 0xff00, ACTION_POINTER_INDEX_SHIFT = 8;
    public static final int AXIS_X = 0, AXIS_Y = 1, AXIS_PRESSURE = 2, AXIS_SIZE = 3, AXIS_VSCROLL = 9, AXIS_HSCROLL = 10, AXIS_Z = 11, AXIS_RX = 12,
        AXIS_RY = 13, AXIS_RZ = 14, AXIS_HAT_X = 15, AXIS_HAT_Y = 16, AXIS_LTRIGGER = 17, AXIS_RTRIGGER = 18, AXIS_THROTTLE = 19,
        AXIS_RUDDER = 20, AXIS_WHEEL = 21, AXIS_GAS = 22, AXIS_BRAKE = 23;
    public static final int TOOL_TYPE_UNKNOWN = 0, TOOL_TYPE_FINGER = 1, INVALID_POINTER_ID = -1;

    public int action;
    public int count;
    public int[] ids = new int[10];
    public float[] xs = new float[10];
    public float[] ys = new float[10];
    public long eventTime, downTime;
    private int source = InputDevice.SOURCE_TOUCHSCREEN, device;
    private float offsetX, offsetY; // what views have added to the window coordinates
    private float[] axes; // of a joystick, by enum henge_pad_axis

    public static MotionEvent obtain(MotionEvent e) {
        MotionEvent copy = new MotionEvent();
        copy.action = e.action; copy.count = e.count; copy.eventTime = e.eventTime; copy.downTime = e.downTime;
        copy.source = e.source; copy.device = e.device; copy.offsetX = e.offsetX; copy.offsetY = e.offsetY; copy.axes = e.axes;
        System.arraycopy(e.ids, 0, copy.ids, 0, e.count);
        System.arraycopy(e.xs, 0, copy.xs, 0, e.count);
        System.arraycopy(e.ys, 0, copy.ys, 0, e.count);
        return copy;
    }
    public static MotionEvent obtain(long downTime, long eventTime, int action, float x, float y, int metaState) {
        MotionEvent e = new MotionEvent();
        e.action = action; e.count = 1; e.downTime = downTime; e.eventTime = eventTime; e.xs[0] = x; e.ys[0] = y;
        return e;
    }
    /** axes: left x y, right x y, left and right trigger, hat x y. */
    public static MotionEvent henge_joystick(int device, long time, float... axes) {
        MotionEvent e = obtain(time, time, ACTION_MOVE, axes[0], axes[1], 0);
        e.source = InputDevice.SOURCE_JOYSTICK;
        e.device = device;
        e.axes = axes;
        return e;
    }
    public void recycle() {}

    public int getAction() { return action; }
    public void setAction(int a) { action = a; }
    public int getActionMasked() { return action & ACTION_MASK; }
    public int getActionIndex() { return (action & ACTION_POINTER_INDEX_MASK) >> ACTION_POINTER_INDEX_SHIFT; }
    public int getPointerCount() { return count; }
    public int getPointerId(int i) { return ids[i]; }
    public int findPointerIndex(int id) { for (int i = 0; i < count; i++) if (ids[i] == id) return i; return -1; }
    public float getX() { return xs[0]; }
    public float getY() { return ys[0]; }
    public float getX(int i) { return xs[i]; }
    public float getY(int i) { return ys[i]; }
    public float getRawX() { return xs[0] - offsetX; }
    public float getRawY() { return ys[0] - offsetY; }
    public void offsetLocation(float dx, float dy) {
        for (int i = 0; i < count; i++) { xs[i] += dx; ys[i] += dy; }
        offsetX += dx;
        offsetY += dy;
    }
    public void setLocation(float x, float y) { offsetLocation(x - xs[0], y - ys[0]); }
    public long getEventTime() { return eventTime; }
    public long getDownTime() { return downTime; }
    public float getPressure() { return 1.0f; }
    public float getPressure(int i) { return 1.0f; }
    public float getSize() { return 0; }
    public float getSize(int i) { return 0; }
    public int getToolType(int i) { return axes == null ? TOOL_TYPE_FINGER : TOOL_TYPE_UNKNOWN; }
    public int getButtonState() { return 0; }
    public int getMetaState() { return 0; }
    public int getFlags() { return 0; }
    public int getEdgeFlags() { return 0; }
    public int getSource() { return source; }
    public int getDeviceId() { return device; }

    public float getAxisValue(int axis) { return getAxisValue(axis, 0); }
    public float getAxisValue(int axis, int pointer) {
        if (axes == null) return axis == AXIS_X ? xs[pointer] : axis == AXIS_Y ? ys[pointer] : axis == AXIS_PRESSURE ? 1 : 0;
        switch (axis) {
        case AXIS_X: return axes[0];
        case AXIS_Y: return axes[1];
        case AXIS_Z: return axes[2];
        case AXIS_RZ: return axes[3];
        case AXIS_LTRIGGER: case AXIS_BRAKE: return axes[4];
        case AXIS_RTRIGGER: case AXIS_GAS: return axes[5];
        case AXIS_HAT_X: return axes[6];
        case AXIS_HAT_Y: return axes[7];
        default: return 0;
        }
    }
    public static String axisToString(int axis) { return "AXIS_" + axis; }

    /** Events are delivered one by one, without batched history. */
    public int getHistorySize() { return 0; }
    public float getHistoricalX(int pos) { throw new IllegalArgumentException("historyPos out of range"); }
    public float getHistoricalY(int pos) { throw new IllegalArgumentException("historyPos out of range"); }
    public float getHistoricalX(int pointer, int pos) { throw new IllegalArgumentException("historyPos out of range"); }
    public float getHistoricalY(int pointer, int pos) { throw new IllegalArgumentException("historyPos out of range"); }
    public float getHistoricalAxisValue(int axis, int pos) { throw new IllegalArgumentException("historyPos out of range"); }
    public float getHistoricalAxisValue(int axis, int pointer, int pos) { throw new IllegalArgumentException("historyPos out of range"); }
    public long getHistoricalEventTime(int pos) { throw new IllegalArgumentException("historyPos out of range"); }
    public String toString() { return "MotionEvent { action=" + action + ", x=" + getX() + ", y=" + getY() + " }"; }
}
