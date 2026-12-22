package java.nio;

public class DoubleBuffer extends Buffer {
    private DoubleBuffer(double[] a, int off, int len) { super(a, 0, 0, 3, a.length, false); limit(off + len); position(off); }
    DoubleBuffer(Buffer b, int from, int cap) { super(b, from, 3, cap); }

    public static DoubleBuffer allocate(int n) { return new DoubleBuffer(new double[n], 0, n); }
    public static DoubleBuffer wrap(double[] a) { return new DoubleBuffer(a, 0, a.length); }
    public static DoubleBuffer wrap(double[] a, int off, int len) { return new DoubleBuffer(a, off, len); }

    public DoubleBuffer slice() { return new DoubleBuffer(this, position << 3, remaining()); }
    public DoubleBuffer duplicate() { DoubleBuffer b = new DoubleBuffer(this, 0, capacity); b.limit(limit); b.position(position); return b; }
    public ByteOrder order() { return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN; }
    public boolean hasArray() { return hb instanceof double[]; }
    public double[] array() { if (!hasArray()) throw new UnsupportedOperationException(); return (double[]) hb; }

    public double get() { return Double.longBitsToDouble(load(take(1), 8)); }
    public double get(int i) { return Double.longBitsToDouble(load(at(i, 1), 8)); }
    public DoubleBuffer put(double v) { store(room(1), 8, Double.doubleToRawLongBits(v)); return this; }
    public DoubleBuffer put(int i, double v) { store(at(i, 1), 8, Double.doubleToRawLongBits(v)); return this; }
    public DoubleBuffer get(double[] a) { return get(a, 0, a.length); }
    public DoubleBuffer get(double[] a, int off, int len) { ByteBuffer.range(a.length, off, len); read(take(len), a, off, len); return this; }
    public DoubleBuffer put(double[] a) { return put(a, 0, a.length); }
    public DoubleBuffer put(double[] a, int off, int len) { ByteBuffer.range(a.length, off, len); write(room(len), a, off, len); return this; }
    public DoubleBuffer put(DoubleBuffer src) { super.put(src); return this; }
}
