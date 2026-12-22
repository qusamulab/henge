package java.lang.reflect;

/** Access checks are not enforced, so setAccessible only records the flag. */
public class AccessibleObject {
    private boolean accessible;
    AccessibleObject() {}
    public void setAccessible(boolean flag) { accessible = flag; }
    public boolean isAccessible() { return accessible; }

    /** arg as an instance of `type`'s box class, widened as Java does for primitives. */
    static Object convert(Class<?> type, Object arg) {
        if (!type.isPrimitive()) {
            if (arg != null && !type.isInstance(arg)) throw mismatch(type, arg);
            return arg;
        }
        if (arg == null) throw mismatch(type, arg);
        if (type == Boolean.TYPE) { if (arg instanceof Boolean) return arg; throw mismatch(type, arg); }
        if (type == Character.TYPE) { if (arg instanceof Character) return arg; throw mismatch(type, arg); }
        int to = rank(type);
        if (arg instanceof Character) {
            if (to < 3) throw mismatch(type, arg);
            arg = Integer.valueOf(((Character) arg).charValue());
        }
        if (!(arg instanceof Number) || rank(arg) == 0 || rank(arg) > to) throw mismatch(type, arg);
        Number n = (Number) arg;
        switch (to) {
        case 1: return n;
        case 2: return Short.valueOf((short) n.intValue());
        case 3: return Integer.valueOf(n.intValue());
        case 4: return Long.valueOf(n.longValue());
        case 5: return Float.valueOf(n.floatValue());
        default: return Double.valueOf(n.doubleValue());
        }
    }
    private static int rank(Class<?> t) {
        return t == Byte.TYPE ? 1 : t == Short.TYPE ? 2 : t == Integer.TYPE ? 3 : t == Long.TYPE ? 4 : t == Float.TYPE ? 5 : 6;
    }
    private static int rank(Object o) {
        return o instanceof Byte ? 1 : o instanceof Short ? 2 : o instanceof Integer ? 3 : o instanceof Long ? 4
            : o instanceof Float ? 5 : o instanceof Double ? 6 : 0;
    }
    private static IllegalArgumentException mismatch(Class<?> type, Object arg) {
        return new IllegalArgumentException("expected " + type.getName() + ", got " + (arg == null ? "null" : arg.getClass().getName()));
    }
    static void checkReceiver(Class<?> declaring, int modifiers, Object receiver) {
        if (Modifier.isStatic(modifiers)) return;
        if (receiver == null) throw new NullPointerException("null receiver");
        if (!declaring.isInstance(receiver)) throw mismatch(declaring, receiver);
    }
}
