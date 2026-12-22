import java.nio.ByteBuffer;

public class JniTest {
    public int value;
    public boolean flag;
    public byte small;
    public static long wide;
    public JniTest(int value) { this.value = value; }
    public int plus(int n) { return value + n; }
    public static int callback(int value) { return value + 5; }
    public static void collect() { System.gc(); }
    public static double many(int a, double x, int b, double y, int c, double z, int d, double u,
                              int e, double v, int f, double w, int g, double q, int h, double r,
                              int i, double s, int j, double t) {
        return a+b+c+d+e+f+g+h+i+j+x+y+z+u+v+w+q+r+s+t;
    }
    public static native int nativeTest();
    public static native double mix(int a, double x, int b, double y, int c, double z, int d, double u,
                                     int e, double v, int f, double w, int g, double q, int h, double r,
                                     int i, double s, int j, double t);
    public static native int registered(int n);
    public static native Object identity(Object value);
    public static int run() {
        System.loadLibrary("jnitest");
        if (nativeTest() != 0) return 1;
        if (mix(1,1.5,2,2.5,3,3.5,4,4.5,5,5.5,6,6.5,7,7.5,8,8.5,9,9.5,10,10.5) != 115.0) return 2;
        if (registered(7) != 21) return 3;
        Object o = new JniTest(8);
        if (identity(o) != o) return 4;
        if (monitors() != 0 || counter != 8000) return 5;
        ByteBuffer made = buffers(ByteBuffer.allocateDirect(8).putInt(0, 0x01020304), ByteBuffer.allocate(8));
        if (made == null || made.get(2) != 42 || !made.isDirect() || made.hasArray()) return 6;
        made.putShort(4, (short) 0x0506);
        if (nativeByte(4) != 5 || nativeByte(5) != 6) return 7;
        try {
            Object[] all = {JniTest.class.getMethod("plus", int.class), JniTest.class.getConstructor(int.class), JniTest.class.getField("value")};
            Object[] again = new Object[3];
            if (reflect(all[0], all[1], all[2], again) == null) return 8;
            for (int i = 0; i < 3; i++) if (!all[i].equals(again[i]) || !all[i].toString().equals(again[i].toString())) return 9;
        } catch (Exception e) {
            return 10;
        }
        return 0;
    }
    public static int counter;
    public static native int monitors();
    public static native ByteBuffer buffers(ByteBuffer java, ByteBuffer heap);
    public static native int nativeByte(int i);
    public static native Object reflect(Object method, Object constructor, Object field, Object[] out);
}
