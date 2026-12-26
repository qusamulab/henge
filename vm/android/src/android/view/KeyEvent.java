package android.view;

public class KeyEvent extends InputEvent {
    public interface Callback {
        boolean onKeyDown(int keyCode, KeyEvent e);
        boolean onKeyUp(int keyCode, KeyEvent e);
    }

    public static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MULTIPLE = 2;
    public static final int META_SHIFT_ON = 1, META_ALT_ON = 2, META_ALT_LEFT_ON = 0x10, META_ALT_RIGHT_ON = 0x20,
        META_SHIFT_LEFT_ON = 0x40, META_SHIFT_RIGHT_ON = 0x80, META_CTRL_ON = 0x1000, META_CTRL_LEFT_ON = 0x2000,
        META_CTRL_RIGHT_ON = 0x4000, META_META_ON = 0x10000, META_META_LEFT_ON = 0x20000, META_META_RIGHT_ON = 0x40000,
        META_CAPS_LOCK_ON = 0x100000;
    public static final int KEYCODE_UNKNOWN = 0, KEYCODE_HOME = 3, KEYCODE_BACK = 4, KEYCODE_0 = 7, KEYCODE_1 = 8, KEYCODE_2 = 9,
        KEYCODE_3 = 10, KEYCODE_4 = 11, KEYCODE_5 = 12, KEYCODE_6 = 13, KEYCODE_7 = 14, KEYCODE_8 = 15,
        KEYCODE_9 = 16, KEYCODE_STAR = 17, KEYCODE_POUND = 18, KEYCODE_DPAD_UP = 19, KEYCODE_DPAD_DOWN = 20, KEYCODE_DPAD_LEFT = 21,
        KEYCODE_DPAD_RIGHT = 22, KEYCODE_DPAD_CENTER = 23, KEYCODE_VOLUME_UP = 24, KEYCODE_VOLUME_DOWN = 25, KEYCODE_A = 29, KEYCODE_B = 30,
        KEYCODE_C = 31, KEYCODE_D = 32, KEYCODE_E = 33, KEYCODE_F = 34, KEYCODE_G = 35, KEYCODE_H = 36,
        KEYCODE_I = 37, KEYCODE_J = 38, KEYCODE_K = 39, KEYCODE_L = 40, KEYCODE_M = 41, KEYCODE_N = 42,
        KEYCODE_O = 43, KEYCODE_P = 44, KEYCODE_Q = 45, KEYCODE_R = 46, KEYCODE_S = 47, KEYCODE_T = 48,
        KEYCODE_U = 49, KEYCODE_V = 50, KEYCODE_W = 51, KEYCODE_X = 52, KEYCODE_Y = 53, KEYCODE_Z = 54,
        KEYCODE_COMMA = 55, KEYCODE_PERIOD = 56, KEYCODE_ALT_LEFT = 57, KEYCODE_ALT_RIGHT = 58, KEYCODE_SHIFT_LEFT = 59, KEYCODE_SHIFT_RIGHT = 60,
        KEYCODE_TAB = 61, KEYCODE_SPACE = 62, KEYCODE_ENTER = 66, KEYCODE_DEL = 67, KEYCODE_GRAVE = 68, KEYCODE_MINUS = 69,
        KEYCODE_EQUALS = 70, KEYCODE_LEFT_BRACKET = 71, KEYCODE_RIGHT_BRACKET = 72, KEYCODE_BACKSLASH = 73, KEYCODE_SEMICOLON = 74, KEYCODE_APOSTROPHE = 75,
        KEYCODE_SLASH = 76, KEYCODE_AT = 77, KEYCODE_PLUS = 81, KEYCODE_MENU = 82, KEYCODE_SEARCH = 84, KEYCODE_PAGE_UP = 92,
        KEYCODE_PAGE_DOWN = 93, KEYCODE_BUTTON_A = 96, KEYCODE_BUTTON_B = 97, KEYCODE_BUTTON_C = 98, KEYCODE_BUTTON_X = 99, KEYCODE_BUTTON_Y = 100,
        KEYCODE_BUTTON_Z = 101, KEYCODE_BUTTON_L1 = 102, KEYCODE_BUTTON_R1 = 103, KEYCODE_BUTTON_L2 = 104, KEYCODE_BUTTON_R2 = 105,
        KEYCODE_BUTTON_THUMBL = 106, KEYCODE_BUTTON_THUMBR = 107, KEYCODE_BUTTON_START = 108, KEYCODE_BUTTON_SELECT = 109, KEYCODE_BUTTON_MODE = 110, KEYCODE_ESCAPE = 111, KEYCODE_FORWARD_DEL = 112, KEYCODE_CTRL_LEFT = 113,
        KEYCODE_CTRL_RIGHT = 114, KEYCODE_CAPS_LOCK = 115, KEYCODE_SCROLL_LOCK = 116, KEYCODE_META_LEFT = 117, KEYCODE_META_RIGHT = 118, KEYCODE_SYSRQ = 120,
        KEYCODE_BREAK = 121, KEYCODE_MOVE_HOME = 122, KEYCODE_MOVE_END = 123, KEYCODE_INSERT = 124, KEYCODE_F1 = 131, KEYCODE_F2 = 132,
        KEYCODE_F3 = 133, KEYCODE_F4 = 134, KEYCODE_F5 = 135, KEYCODE_F6 = 136, KEYCODE_F7 = 137, KEYCODE_F8 = 138,
        KEYCODE_F9 = 139, KEYCODE_F10 = 140, KEYCODE_F11 = 141, KEYCODE_F12 = 142, KEYCODE_NUM_LOCK = 143, KEYCODE_NUMPAD_0 = 144,
        KEYCODE_NUMPAD_1 = 145, KEYCODE_NUMPAD_2 = 146, KEYCODE_NUMPAD_3 = 147, KEYCODE_NUMPAD_4 = 148, KEYCODE_NUMPAD_5 = 149, KEYCODE_NUMPAD_6 = 150,
        KEYCODE_NUMPAD_7 = 151, KEYCODE_NUMPAD_8 = 152, KEYCODE_NUMPAD_9 = 153, KEYCODE_NUMPAD_DIVIDE = 154, KEYCODE_NUMPAD_MULTIPLY = 155, KEYCODE_NUMPAD_SUBTRACT = 156,
        KEYCODE_NUMPAD_ADD = 157, KEYCODE_NUMPAD_DOT = 158, KEYCODE_NUMPAD_ENTER = 160, KEYCODE_NUMPAD_EQUALS = 161;

    // US layout
    private static final String SHIFTED_DIGITS = ")!@#$%^&*(";
    private static final String PUNCTUATION = "`-=[]\\;'/@", SHIFTED_PUNCTUATION = "~_+{}|:\"?@"; // from KEYCODE_GRAVE

    private final long downTime, eventTime;
    private final int action, code, repeat, meta, device, source;
    boolean tracking;

    public KeyEvent(int action, int code) { this(0, 0, action, code, 0, 0); }
    public KeyEvent(long downTime, long eventTime, int action, int code, int repeat) { this(downTime, eventTime, action, code, repeat, 0); }
    public KeyEvent(long downTime, long eventTime, int action, int code, int repeat, int meta) {
        this(downTime, eventTime, action, code, repeat, meta, 0, 0, 0, InputDevice.SOURCE_KEYBOARD);
    }
    public KeyEvent(long downTime, long eventTime, int action, int code, int repeat, int meta, int device, int scanCode, int flags, int source) {
        this.downTime = downTime;
        this.eventTime = eventTime;
        this.action = action;
        this.code = code;
        this.repeat = repeat;
        this.meta = meta;
        this.device = device;
        this.source = source;
    }

    public final int getAction() { return action; }
    public final int getKeyCode() { return code; }
    public final int getRepeatCount() { return repeat; }
    public final int getMetaState() { return meta; }
    public final int getScanCode() { return 0; }
    public final int getFlags() { return 0; }
    public final int getDeviceId() { return device; }
    public final int getSource() { return source; }
    public final long getDownTime() { return downTime; }
    public final long getEventTime() { return eventTime; }
    public final boolean isShiftPressed() { return (meta & META_SHIFT_ON) != 0; }
    public final boolean isAltPressed() { return (meta & META_ALT_ON) != 0; }
    public final boolean isCtrlPressed() { return (meta & META_CTRL_ON) != 0; }
    public final boolean isMetaPressed() { return (meta & META_META_ON) != 0; }
    public final boolean isCapsLockOn() { return (meta & META_CAPS_LOCK_ON) != 0; }
    public final boolean isSystem() { return code == KEYCODE_BACK || code == KEYCODE_HOME || code == KEYCODE_MENU; }
    public final boolean isCanceled() { return false; }
    /** Asks for the matching key-up to report isTracking(). */
    public final void startTracking() { tracking = true; }
    public final boolean isTracking() { return tracking; }
    /** Loaded on first use. */
    private static final class Names {
        /** From KEYCODE_UNKNOWN to KEYCODE_NUMPAD_EQUALS. */
        static final String[] ALL = {
            "UNKNOWN", "SOFT_LEFT", "SOFT_RIGHT", "HOME", "BACK", "CALL", "ENDCALL", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "STAR",
            "POUND", "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT", "DPAD_CENTER", "VOLUME_UP", "VOLUME_DOWN", "POWER", "CAMERA", "CLEAR",
            "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
            "COMMA", "PERIOD", "ALT_LEFT", "ALT_RIGHT", "SHIFT_LEFT", "SHIFT_RIGHT", "TAB", "SPACE", "SYM", "EXPLORER", "ENVELOPE", "ENTER",
            "DEL", "GRAVE", "MINUS", "EQUALS", "LEFT_BRACKET", "RIGHT_BRACKET", "BACKSLASH", "SEMICOLON", "APOSTROPHE", "SLASH", "AT", "NUM",
            "HEADSETHOOK", "FOCUS", "PLUS", "MENU", "NOTIFICATION", "SEARCH", "MEDIA_PLAY_PAUSE", "MEDIA_STOP", "MEDIA_NEXT", "MEDIA_PREVIOUS",
            "MEDIA_REWIND", "MEDIA_FAST_FORWARD", "MUTE", "PAGE_UP", "PAGE_DOWN", "PICTSYMBOLS", "SWITCH_CHARSET", "BUTTON_A", "BUTTON_B",
            "BUTTON_C", "BUTTON_X", "BUTTON_Y", "BUTTON_Z", "BUTTON_L1", "BUTTON_R1", "BUTTON_L2", "BUTTON_R2", "BUTTON_THUMBL", "BUTTON_THUMBR",
            "BUTTON_START", "BUTTON_SELECT", "BUTTON_MODE", "ESCAPE", "FORWARD_DEL", "CTRL_LEFT", "CTRL_RIGHT", "CAPS_LOCK", "SCROLL_LOCK",
            "META_LEFT", "META_RIGHT", "FUNCTION", "SYSRQ", "BREAK", "MOVE_HOME", "MOVE_END", "INSERT", "FORWARD", "MEDIA_PLAY", "MEDIA_PAUSE",
            "MEDIA_CLOSE", "MEDIA_EJECT", "MEDIA_RECORD", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12", "NUM_LOCK",
            "NUMPAD_0", "NUMPAD_1", "NUMPAD_2", "NUMPAD_3", "NUMPAD_4", "NUMPAD_5", "NUMPAD_6", "NUMPAD_7", "NUMPAD_8", "NUMPAD_9",
            "NUMPAD_DIVIDE", "NUMPAD_MULTIPLY", "NUMPAD_SUBTRACT", "NUMPAD_ADD", "NUMPAD_DOT", "NUMPAD_COMMA", "NUMPAD_ENTER", "NUMPAD_EQUALS"
        };
    }
    public static String keyCodeToString(int code) { return code >= 0 && code < Names.ALL.length ? "KEYCODE_" + Names.ALL[code] : Integer.toString(code); }
    public static final boolean isGamepadButton(int code) { return code >= KEYCODE_BUTTON_A && code <= KEYCODE_BUTTON_MODE; }
    public final boolean isPrintingKey() { return getUnicodeChar() > ' '; }

    public int getUnicodeChar() { return getUnicodeChar(meta); }
    public int getUnicodeChar(int meta) {
        boolean shift = (meta & META_SHIFT_ON) != 0;
        if ((meta & (META_CTRL_ON | META_META_ON)) != 0) return 0;
        if (code >= KEYCODE_A && code <= KEYCODE_Z)
            return (shift != ((meta & META_CAPS_LOCK_ON) != 0) ? 'A' : 'a') + code - KEYCODE_A;
        if (code >= KEYCODE_0 && code <= KEYCODE_9) return shift ? SHIFTED_DIGITS.charAt(code - KEYCODE_0) : '0' + code - KEYCODE_0;
        if (code >= KEYCODE_GRAVE && code <= KEYCODE_AT) return (shift ? SHIFTED_PUNCTUATION : PUNCTUATION).charAt(code - KEYCODE_GRAVE);
        if (code >= KEYCODE_NUMPAD_0 && code <= KEYCODE_NUMPAD_9) return '0' + code - KEYCODE_NUMPAD_0;
        switch (code) {
        case KEYCODE_SPACE: return ' ';
        case KEYCODE_COMMA: return shift ? '<' : ',';
        case KEYCODE_PERIOD: return shift ? '>' : '.';
        case KEYCODE_ENTER: case KEYCODE_NUMPAD_ENTER: return 10;
        case KEYCODE_TAB: return 9;
        case KEYCODE_STAR: case KEYCODE_NUMPAD_MULTIPLY: return '*';
        case KEYCODE_POUND: return '#';
        case KEYCODE_PLUS: case KEYCODE_NUMPAD_ADD: return '+';
        case KEYCODE_NUMPAD_DIVIDE: return '/';
        case KEYCODE_NUMPAD_SUBTRACT: return '-';
        case KEYCODE_NUMPAD_DOT: return '.';
        case KEYCODE_NUMPAD_EQUALS: return '=';
        default: return 0;
        }
    }
}
