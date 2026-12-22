package java.lang;

import java.util.HashMap;

public class ThreadLocal<T> {
    protected T initialValue() { return null; }

    private static HashMap<ThreadLocal<?>, java.lang.Object> locals() {
        Thread t = Thread.currentThread();
        if (t.locals == null) t.locals = new HashMap<ThreadLocal<?>, java.lang.Object>();
        return t.locals;
    }

    public T get() {
        HashMap<ThreadLocal<?>, java.lang.Object> m = locals();
        if (!m.containsKey(this)) m.put(this, initialValue());
        return (T) m.get(this);
    }
    public void set(T v) { locals().put(this, v); }
    public void remove() { locals().remove(this); }
}
