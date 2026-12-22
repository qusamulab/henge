package java.lang;

import java.lang.Object;
import java.lang.String;
import java.lang.reflect.Constructor;
import java.lang.reflect.Executable;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.ArrayList;

public final class Class<T> {
    private long handle; // the VM's Class*

    private Class() {}

    public native String getName();

    public String getSimpleName() {
        String n = getName();
        int i = Math.max(n.lastIndexOf('.'), n.lastIndexOf('$'));
        return n.substring(i + 1);
    }

    public String getCanonicalName() { return getName().replace('$', '.'); }

    public native boolean isInstance(Object o);

    public native boolean isArray();

    public native boolean isInterface();

    public native T[] getEnumConstants();

    public native Class<? super T> getSuperclass();

    public native Class<?> getComponentType();

    public boolean desiredAssertionStatus() { return false; }

    public static native Class<?> forName(String name) throws ClassNotFoundException;

    static native <U> Class<U> getPrimitiveClass(String name);

    public boolean isPrimitive() { return getName().length() <= 7 && getPrimitiveClassCheck(getName()); }

    private static boolean getPrimitiveClassCheck(String n) {
        return n.equals("int") || n.equals("long") || n.equals("short") || n.equals("byte") || n.equals("char")
            || n.equals("boolean") || n.equals("float") || n.equals("double") || n.equals("void");
    }

    public String toString() { return (isInterface() ? "interface " : "class ") + getName(); }

    public native int hashCode();

    public native int getModifiers();
    public native Class<?>[] getInterfaces();
    public native boolean isAssignableFrom(Class<?> c);
    public T cast(Object o) {
        if (o != null && !isInstance(o)) throw new ClassCastException(o.getClass().getName() + " cannot be cast to " + getName());
        return (T) o;
    }
    public boolean isEnum() { return getSuperclass() == (Class) Enum.class; }

    /* ---- reflection: the members this class declares, as VM handles ---- */

    private static final int METHODS = 0, CONSTRUCTORS = 1, FIELDS = 2;
    private native long[] members(int kind);

    public Method[] getDeclaredMethods() {
        long[] h = members(METHODS);
        Method[] out = new Method[h.length];
        for (int i = 0; i < h.length; i++) out[i] = new Method(h[i]);
        return out;
    }
    public Constructor<?>[] getDeclaredConstructors() {
        long[] h = members(CONSTRUCTORS);
        Constructor<?>[] out = new Constructor<?>[h.length];
        for (int i = 0; i < h.length; i++) out[i] = new Constructor<T>(h[i]);
        return out;
    }
    public Field[] getDeclaredFields() {
        long[] h = members(FIELDS);
        Field[] out = new Field[h.length];
        for (int i = 0; i < h.length; i++) out[i] = new Field(h[i]);
        return out;
    }

    /** Public methods, inherited ones included; an overridden method is listed once. */
    public Method[] getMethods() {
        ArrayList<Method> out = new ArrayList<Method>();
        addMethods(out);
        return out.toArray(new Method[out.size()]);
    }
    private void addMethods(ArrayList<Method> out) {
        for (Method m : getDeclaredMethods())
            if (Modifier.isPublic(m.getModifiers()) && !listed(out, m)) out.add(m);
        if (getSuperclass() != null) getSuperclass().addMethods(out);
        for (Class<?> i : getInterfaces()) i.addMethods(out);
    }
    private static boolean listed(ArrayList<Method> all, Method m) {
        for (int i = 0; i < all.size(); i++) {
            Method o = all.get(i);
            if (o.getName().equals(m.getName()) && o.getReturnType() == m.getReturnType() && takes(o, m.getParameterTypes())) return true;
        }
        return false;
    }
    public Constructor<?>[] getConstructors() {
        ArrayList<Constructor<?>> out = new ArrayList<Constructor<?>>();
        for (Constructor<?> c : getDeclaredConstructors()) if (Modifier.isPublic(c.getModifiers())) out.add(c);
        return out.toArray(new Constructor<?>[out.size()]);
    }
    public Field[] getFields() {
        ArrayList<Field> out = new ArrayList<Field>();
        addFields(out);
        return out.toArray(new Field[out.size()]);
    }
    private void addFields(ArrayList<Field> out) {
        for (Field f : getDeclaredFields()) if (Modifier.isPublic(f.getModifiers()) && !out.contains(f)) out.add(f);
        for (Class<?> i : getInterfaces()) i.addFields(out);
        if (getSuperclass() != null) getSuperclass().addFields(out);
    }

    private static boolean takes(Executable e, Class<?>[] want) {
        if (e.getParameterCount() != (want == null ? 0 : want.length)) return false;
        Class<?>[] have = e.getParameterTypes();
        for (int i = 0; i < have.length; i++) if (have[i] != want[i]) return false;
        return true;
    }
    private Method declared(String name, Class<?>[] types) {
        Method bridge = null;
        for (Method m : getDeclaredMethods()) {
            if (!m.getName().equals(name) || !takes(m, types)) continue;
            if (!m.isSynthetic()) return m;
            bridge = m; // a covariant override's compiler-made twin
        }
        return bridge;
    }
    private Method inherited(String name, Class<?>[] types) {
        for (Class<?> c = this; c != null; c = c.getSuperclass()) {
            Method m = c.declared(name, types);
            if (m != null && Modifier.isPublic(m.getModifiers())) return m;
        }
        for (Class<?> c = this; c != null; c = c.getSuperclass())
            for (Class<?> i : c.getInterfaces()) {
                Method m = i.inherited(name, types);
                if (m != null) return m;
            }
        return null;
    }
    public Method getDeclaredMethod(String name, Class<?>... types) throws NoSuchMethodException {
        Method m = declared(name, types);
        if (m == null) throw new NoSuchMethodException(getName() + "." + name);
        return m;
    }
    public Method getMethod(String name, Class<?>... types) throws NoSuchMethodException {
        Method m = inherited(name, types);
        if (m == null) throw new NoSuchMethodException(getName() + "." + name);
        return m;
    }
    public Constructor<T> getDeclaredConstructor(Class<?>... types) throws NoSuchMethodException {
        for (Constructor<?> c : getDeclaredConstructors()) if (takes(c, types)) return (Constructor<T>) c;
        throw new NoSuchMethodException(getName() + ".<init>");
    }
    public Constructor<T> getConstructor(Class<?>... types) throws NoSuchMethodException {
        Constructor<T> c = getDeclaredConstructor(types);
        if (!Modifier.isPublic(c.getModifiers())) throw new NoSuchMethodException(getName() + ".<init>");
        return c;
    }
    public Field getDeclaredField(String name) throws NoSuchFieldException {
        for (Field f : getDeclaredFields()) if (f.getName().equals(name)) return f;
        throw new NoSuchFieldException(name);
    }
    public Field getField(String name) throws NoSuchFieldException {
        for (Field f : getFields()) if (f.getName().equals(name)) return f;
        throw new NoSuchFieldException(name);
    }
    public T newInstance() throws InstantiationException, IllegalAccessException {
        try {
            return getDeclaredConstructor().newInstance();
        } catch (NoSuchMethodException e) {
            throw new InstantiationException(getName());
        } catch (InvocationTargetException e) {
            Class.<RuntimeException>rethrow(e.getCause());
            return null;
        }
    }
    private static <E extends Throwable> void rethrow(Throwable t) throws E { throw (E) t; }
}
