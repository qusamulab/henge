package java.lang.reflect;

/** What Method and Constructor share: a handle to the VM's Method. */
public abstract class Executable extends AccessibleObject implements Member {
    final long handle;
    private Class<?>[] types; // parameters, then the result

    Executable(long handle) { this.handle = handle; }

    static native String name(long handle);
    static native Class<?> declaring(long handle);
    static native int modifiers(long handle);
    private static native Class<?>[] types(long handle);
    /** Calls it; args are already the exact box classes. The callee's exceptions come out unwrapped. */
    static native Object invoke(long handle, Object receiver, Object[] args);

    public String getName() { return name(handle); }
    public Class<?> getDeclaringClass() { return declaring(handle); }
    public int getModifiers() { return modifiers(handle) & 0xfff; }
    public boolean isVarArgs() { return (getModifiers() & 0x80) != 0; }
    public boolean isSynthetic() { return (modifiers(handle) & 0x1000) != 0; }
    public int getParameterCount() { return allTypes().length - 1; }
    public Class<?>[] getParameterTypes() {
        Class<?>[] all = allTypes(), out = new Class<?>[all.length - 1];
        System.arraycopy(all, 0, out, 0, out.length);
        return out;
    }
    final Class<?>[] allTypes() { if (types == null) types = types(handle); return types; }
    final Object[] convertAll(Object[] args) {
        Class<?>[] all = allTypes();
        int n = args == null ? 0 : args.length;
        if (n != all.length - 1) throw new IllegalArgumentException("expected " + (all.length - 1) + " arguments, got " + n);
        Object[] out = new Object[n];
        for (int i = 0; i < n; i++) out[i] = convert(all[i], args[i]);
        return out;
    }

    public boolean equals(Object o) { return o instanceof Executable && ((Executable) o).handle == handle; }
    public int hashCode() { return getDeclaringClass().getName().hashCode() ^ getName().hashCode(); }
    public String toString() {
        StringBuilder b = new StringBuilder(getDeclaringClass().getName()).append('.').append(getName()).append('(');
        Class<?>[] p = getParameterTypes();
        for (int i = 0; i < p.length; i++) b.append(i > 0 ? "," : "").append(p[i].getName());
        return b.append(')').toString();
    }
}
