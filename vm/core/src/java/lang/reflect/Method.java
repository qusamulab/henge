package java.lang.reflect;

public final class Method extends Executable {
    /** For the VM and java.lang.Class only. */
    public Method(long handle) { super(handle); }

    public Class<?> getReturnType() { Class<?>[] all = allTypes(); return all[all.length - 1]; }
    public Object invoke(Object receiver, Object... args) throws IllegalAccessException, InvocationTargetException {
        checkReceiver(getDeclaringClass(), getModifiers(), receiver);
        Object[] converted = convertAll(args);
        try {
            return invoke(handle, receiver, converted);
        } catch (Throwable e) {
            throw new InvocationTargetException(e);
        }
    }
}
