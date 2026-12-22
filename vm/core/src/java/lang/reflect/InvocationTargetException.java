package java.lang.reflect;

public class InvocationTargetException extends ReflectiveOperationException {
    public InvocationTargetException(Throwable target) { super(null, target); }
    public Throwable getTargetException() { return getCause(); }
}
