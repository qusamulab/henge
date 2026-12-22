package java.lang.reflect;

public final class Constructor<T> extends Executable {
    /** For the VM and java.lang.Class only. */
    public Constructor(long handle) { super(handle); }

    public String getName() { return getDeclaringClass().getName(); }
    private static native Object allocate(Class<?> c);
    public T newInstance(Object... args) throws InstantiationException, IllegalAccessException, InvocationTargetException {
        Class<?> c = getDeclaringClass();
        if (Modifier.isAbstract(c.getModifiers())) throw new InstantiationException(c.getName());
        Object[] converted = convertAll(args);
        try {
            Object o = allocate(c);
            invoke(handle, o, converted);
            return (T) o;
        } catch (Throwable e) {
            throw new InvocationTargetException(e);
        }
    }
}
