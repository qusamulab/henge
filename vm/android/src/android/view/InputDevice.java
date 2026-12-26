package android.view;

import java.util.ArrayList;
import java.util.List;

/** Device 0 is the touchscreen and keyboard; 1 to 4 are the game controllers the host has connected. */
public final class InputDevice {
    public static final int SOURCE_CLASS_BUTTON = 1, SOURCE_CLASS_POINTER = 2, SOURCE_CLASS_JOYSTICK = 0x10, SOURCE_CLASS_MASK = 0xff,
        SOURCE_UNKNOWN = 0, SOURCE_KEYBOARD = 0x101, SOURCE_DPAD = 0x201, SOURCE_GAMEPAD = 0x401, SOURCE_TOUCHSCREEN = 0x1002, SOURCE_MOUSE = 0x2002,
        SOURCE_JOYSTICK = 0x1000010, SOURCE_ANY = 0xffffff00;
    public static final int KEYBOARD_TYPE_NONE = 0, KEYBOARD_TYPE_NON_ALPHABETIC = 1, KEYBOARD_TYPE_ALPHABETIC = 2;
    private static final int[] AXES = {MotionEvent.AXIS_X, MotionEvent.AXIS_Y, MotionEvent.AXIS_Z, MotionEvent.AXIS_RZ, MotionEvent.AXIS_HAT_X,
        MotionEvent.AXIS_HAT_Y, MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_RTRIGGER, MotionEvent.AXIS_BRAKE, MotionEvent.AXIS_GAS};
    private static final InputDevice BUILT_IN = new InputDevice(0, "henge", SOURCE_TOUCHSCREEN | SOURCE_KEYBOARD);
    public static final int HENGE_MAX_ID = 4;
    private static final InputDevice[] pads = new InputDevice[HENGE_MAX_ID];

    public static final class MotionRange {
        private final int axis;
        private final float min;

        MotionRange(int axis) { this.axis = axis; min = axis >= MotionEvent.AXIS_LTRIGGER ? 0 : -1; }
        public int getAxis() { return axis; }
        public int getSource() { return SOURCE_JOYSTICK; }
        public boolean isFromSource(int source) { return (SOURCE_JOYSTICK & source) == source; }
        public float getMin() { return min; }
        public float getMax() { return 1; }
        public float getRange() { return 1 - min; }
        public float getFlat() { return 0; }
        public float getFuzz() { return 0; }
        public float getResolution() { return 0; }
    }

    private final int id, sources;
    private final String name;

    private InputDevice(int id, String name, int sources) { this.id = id; this.name = name; this.sources = sources; }

    public static int[] getDeviceIds() {
        synchronized (pads) {
            int n = 1;
            for (InputDevice d : pads) if (d != null) n++;
            int[] ids = new int[n];
            n = 1;
            for (InputDevice d : pads) if (d != null) ids[n++] = d.id;
            return ids;
        }
    }
    public static InputDevice getDevice(int id) {
        if (id == 0) return BUILT_IN;
        synchronized (pads) { return id > 0 && id <= pads.length ? pads[id - 1] : null; }
    }
    /** Called by the host on the main thread; name null: disconnected. */
    public static void henge_connect(int pad, String name) {
        boolean known;
        synchronized (pads) {
            known = pads[pad] != null;
            pads[pad] = name == null ? null : new InputDevice(pad + 1, name, SOURCE_GAMEPAD | SOURCE_JOYSTICK | SOURCE_KEYBOARD);
        }
        android.hardware.input.InputManager.henge_changed(pad + 1, known, name != null);
    }

    public int getId() { return id; }
    public String getName() { return name; }
    public String getDescriptor() { return "henge-" + id + "-" + name; }
    public int getSources() { return sources; }
    public boolean supportsSource(int source) { return (sources & source) == source; }
    public int getControllerNumber() { return id; }
    public int getVendorId() { return 0; }
    public int getProductId() { return 0; }
    public boolean isVirtual() { return false; }
    public boolean isExternal() { return id != 0; }
    public boolean isEnabled() { return true; }
    public int getKeyboardType() { return id == 0 ? KEYBOARD_TYPE_ALPHABETIC : KEYBOARD_TYPE_NON_ALPHABETIC; }
    public List<MotionRange> getMotionRanges() {
        ArrayList<MotionRange> ranges = new ArrayList<MotionRange>();
        if (id != 0) for (int axis : AXES) ranges.add(new MotionRange(axis));
        return ranges;
    }
    public MotionRange getMotionRange(int axis) {
        for (MotionRange r : getMotionRanges()) if (r.axis == axis) return r;
        return null;
    }
    public MotionRange getMotionRange(int axis, int source) {
        MotionRange r = getMotionRange(axis);
        return r != null && r.isFromSource(source) ? r : null;
    }
    public boolean[] hasKeys(int... keys) {
        boolean[] has = new boolean[keys.length];
        for (int i = 0; i < keys.length; i++)
            has[i] = id == 0 ? !KeyEvent.isGamepadButton(keys[i])
                : KeyEvent.isGamepadButton(keys[i]) && keys[i] != KeyEvent.KEYCODE_BUTTON_C && keys[i] != KeyEvent.KEYCODE_BUTTON_Z;
        return has;
    }
    public String toString() { return "Input Device " + id + ": " + name; }
}
