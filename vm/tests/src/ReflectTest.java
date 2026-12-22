import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.nio.BufferOverflowException;
import java.nio.BufferUnderflowException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.DoubleBuffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import java.nio.LongBuffer;

/** java.lang.reflect and java.nio. */
public class ReflectTest {
    static int failures;
    static void check(String what, boolean ok) {
        System.out.println((ok ? "PASS  " : "FAIL  ") + what);
        if (!ok) failures++;
    }

    interface Shape { double area(); }
    public static class Base {
        public int id = 3;
        protected String hidden = "h";
        public Object self() { return this; }
        public String name() { return "base"; }
    }
    public static class Square extends Base implements Shape {
        public static final int SIDES = 4;
        private double side;
        public long wide;
        public Square() { this(1); }
        public Square(double side) { if (side < 0) throw new IllegalArgumentException("negative"); this.side = side; }
        public double area() { return side * side; }
        public Square self() { return this; }
        public String name() { return "square"; }
        private int secret(int a, long b, String c, char d) { return a + (int) b + c.length() + d; }
        public static int fail(int x) { throw new UnsupportedOperationException("fail " + x); }
        public static void nothing() {}
    }

    static void reflection() throws Exception {
        Class<Square> c = Square.class;
        Constructor<Square> make = c.getConstructor(double.class);
        Square s = make.newInstance(3); // int widened to double
        check("constructor", s.area() == 9 && c.newInstance().area() == 1);
        try { make.newInstance(-1.0); check("constructor exception", false); }
        catch (InvocationTargetException e) { check("constructor exception", "negative".equals(e.getCause().getMessage())); }
        check("invoke", ((Double) c.getMethod("area").invoke(s)).doubleValue() == 9 && ((Double) Shape.class.getMethod("area").invoke(s)).doubleValue() == 9);
        check("virtual invoke", Base.class.getMethod("name").invoke(s).equals("square"));
        Method secret = c.getDeclaredMethod("secret", int.class, long.class, String.class, char.class);
        secret.setAccessible(true);
        check("private, mixed arguments", secret.invoke(s, (byte) 1, 20, "abc", 'A').equals(89) && Modifier.isPrivate(secret.getModifiers()));
        check("void", c.getMethod("nothing").invoke(null) == null && c.getMethod("nothing").getReturnType() == void.class);
        try { c.getMethod("fail", int.class).invoke(null, 5); check("target exception", false); }
        catch (InvocationTargetException e) { check("target exception", e.getCause().getMessage().equals("fail 5")); }
        int bad = 0;
        try { c.getMethod("fail", int.class).invoke(null, 5L); } catch (IllegalArgumentException e) { bad++; }
        try { c.getMethod("fail", int.class).invoke(null); } catch (IllegalArgumentException e) { bad++; }
        try { c.getMethod("area").invoke("no"); } catch (IllegalArgumentException e) { bad++; }
        try { c.getMethod("area").invoke(null); } catch (NullPointerException e) { bad++; }
        try { c.getMethod("secret"); } catch (NoSuchMethodException e) { bad++; }
        try { c.getField("side"); } catch (NoSuchFieldException e) { bad++; }
        try { Shape.class.newInstance(); } catch (InstantiationException e) { bad++; }
        check("misuse is reported", bad == 7);
        check("covariant override", c.getMethod("self").getReturnType() == c);
        int names = 0;
        for (Method m : c.getMethods()) if (m.getName().equals("name")) names++;
        check("getMethods", names == 1);

        Field side = c.getDeclaredField("side"), id = c.getField("id");
        side.setAccessible(true);
        side.set(s, 5);
        id.setInt(s, 8);
        c.getField("wide").setLong(s, 1L << 40);
        check("fields", side.getDouble(s) == 5 && s.id == 8 && id.get(s).equals(8) && s.wide == 1L << 40 && id.getType() == int.class);
        check("static field", c.getField("SIDES").getInt(null) == 4);
        try { c.getField("SIDES").set(null, 5); check("final field", false); } catch (IllegalAccessException e) { check("final field", true); }
        check("class queries", Base.class.isAssignableFrom(c) && !c.isAssignableFrom(Base.class) && c.getInterfaces()[0] == Shape.class);
        check("string constructor", String.class.getConstructor(String.class).newInstance("made").equals("made"));
    }

    static void buffers() {
        ByteBuffer b = ByteBuffer.allocateDirect(32);
        check("big endian by default", b.order() == ByteOrder.BIG_ENDIAN && b.putInt(1).get(3) == 1);
        b.putLong(0x1122334455667788L).putDouble(1.5).putChar('x').putFloat(-2f).put((byte) -7);
        b.flip();
        check("typed round trip", b.getInt() == 1 && b.getLong() == 0x1122334455667788L && b.getDouble() == 1.5
            && b.getChar() == 'x' && b.getFloat() == -2f && b.get() == -7 && !b.hasRemaining());
        int bad = 0;
        try { b.get(); } catch (BufferUnderflowException e) { bad++; }
        try { b.put((byte) 0); } catch (BufferOverflowException e) { bad++; }
        try { b.getInt(b.limit() - 3); } catch (IndexOutOfBoundsException e) { bad++; }
        try { b.getInt(-1); } catch (IndexOutOfBoundsException e) { bad++; }
        try { b.get(new byte[2], 1, 2); } catch (IndexOutOfBoundsException e) { bad++; }
        check("bounds", bad == 5);
        b.clear();
        IntBuffer big = b.asIntBuffer();
        big.put(new int[] {1, 2, 3}).flip();
        check("view keeps the order", b.get(3) == 1 && b.get(11) == 3 && big.isDirect() && !big.hasArray());
        LongBuffer little = ByteBuffer.allocate(16).order(ByteOrder.LITTLE_ENDIAN).asLongBuffer();
        IntBuffer target = ByteBuffer.allocateDirect(12).order(ByteOrder.nativeOrder()).asIntBuffer();
        target.put(big);
        int[] out = new int[3];
        target.flip();
        target.get(out);
        check("copy between orders", out[0] == 1 && out[2] == 3 && !big.hasRemaining() && !little.isDirect());
        float[] shared = {1, 2, 3, 4};
        FloatBuffer f = FloatBuffer.wrap(shared, 1, 2);
        f.put(9);
        check("wrap shares the array", shared[1] == 9 && f.array() == shared && f.remaining() == 1);
        b.clear();
        b.position(4);
        ByteBuffer s = b.slice();
        s.put(0, (byte) 77);
        check("slice", b.get(4) == 77 && s.capacity() == 28 && s.arrayOffset() == b.arrayOffset() + 4);
        b.compact();
        check("compact", b.get(0) == 77 && b.position() == 28);
        DoubleBuffer d = DoubleBuffer.allocate(2).put(0.25).put(4);
        check("double", d.get(0) == 0.25 && d.get(1) == 4);
    }

    public static int run() throws Exception {
        reflection();
        buffers();
        return failures;
    }
}
