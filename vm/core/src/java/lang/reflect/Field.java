package java.lang.reflect;

public final class Field extends AccessibleObject implements Member {
    private final long handle; // the VM's Field

    /** For the VM and java.lang.Class only. */
    public Field(long handle) { this.handle = handle; }

    private static native String name(long handle);
    private static native Class<?> declaring(long handle);
    private static native Class<?> type(long handle);
    private static native int modifiers(long handle);
    private static native Object load(long handle, Object receiver);
    private static native void store(long handle, Object receiver, Object value);

    public String getName() { return name(handle); }
    public Class<?> getDeclaringClass() { return declaring(handle); }
    public Class<?> getType() { return type(handle); }
    public int getModifiers() { return modifiers(handle) & 0xffff; }
    public Object get(Object o) throws IllegalAccessException {
        checkReceiver(getDeclaringClass(), getModifiers(), o);
        return load(handle, o);
    }
    public void set(Object o, Object value) throws IllegalAccessException {
        checkReceiver(getDeclaringClass(), getModifiers(), o);
        if (Modifier.isFinal(getModifiers()) && (Modifier.isStatic(getModifiers()) || !isAccessible()))
            throw new IllegalAccessException("final field " + this);
        store(handle, o, convert(getType(), value));
    }
    public boolean getBoolean(Object o) throws IllegalAccessException { return ((Boolean) convert(Boolean.TYPE, get(o))).booleanValue(); }
    public void setBoolean(Object o, boolean v) throws IllegalAccessException { set(o, Boolean.valueOf(v)); }
    public byte getByte(Object o) throws IllegalAccessException { return ((Byte) convert(Byte.TYPE, get(o))).byteValue(); }
    public void setByte(Object o, byte v) throws IllegalAccessException { set(o, Byte.valueOf(v)); }
    public char getChar(Object o) throws IllegalAccessException { return ((Character) convert(Character.TYPE, get(o))).charValue(); }
    public void setChar(Object o, char v) throws IllegalAccessException { set(o, Character.valueOf(v)); }
    public short getShort(Object o) throws IllegalAccessException { return ((Short) convert(Short.TYPE, get(o))).shortValue(); }
    public void setShort(Object o, short v) throws IllegalAccessException { set(o, Short.valueOf(v)); }
    public int getInt(Object o) throws IllegalAccessException { return ((Integer) convert(Integer.TYPE, get(o))).intValue(); }
    public void setInt(Object o, int v) throws IllegalAccessException { set(o, Integer.valueOf(v)); }
    public long getLong(Object o) throws IllegalAccessException { return ((Long) convert(Long.TYPE, get(o))).longValue(); }
    public void setLong(Object o, long v) throws IllegalAccessException { set(o, Long.valueOf(v)); }
    public float getFloat(Object o) throws IllegalAccessException { return ((Float) convert(Float.TYPE, get(o))).floatValue(); }
    public void setFloat(Object o, float v) throws IllegalAccessException { set(o, Float.valueOf(v)); }
    public double getDouble(Object o) throws IllegalAccessException { return ((Double) convert(Double.TYPE, get(o))).doubleValue(); }
    public void setDouble(Object o, double v) throws IllegalAccessException { set(o, Double.valueOf(v)); }

    public boolean equals(Object o) { return o instanceof Field && ((Field) o).handle == handle; }
    public int hashCode() { return getDeclaringClass().getName().hashCode() ^ getName().hashCode(); }
    public String toString() { return getType().getName() + " " + getDeclaringClass().getName() + "." + getName(); }
}
