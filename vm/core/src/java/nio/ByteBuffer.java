package java.nio;

public class ByteBuffer extends Buffer implements Comparable<ByteBuffer> {
    /** Array data starts 20 bytes into a 16-byte aligned block; direct buffers are aligned like malloc's. */
    private static final int ALIGN = 12;

    private ByteBuffer(byte[] hb, long address, int off, int cap, boolean direct) { super(hb, address, off, 0, cap, direct); big = true; }
    private ByteBuffer(ByteBuffer b, int from, int cap) { super(b, from, 0, cap); big = true; }

    public static ByteBuffer allocate(int n) { return new ByteBuffer(new byte[n], 0, 0, n, false); }
    public static ByteBuffer allocateDirect(int n) {
        if (n < 0) throw new IllegalArgumentException("capacity " + n);
        return new ByteBuffer(new byte[n + ALIGN], 0, ALIGN, n, true);
    }
    public static ByteBuffer wrap(byte[] a) { return new ByteBuffer(a, 0, 0, a.length, false); }
    public static ByteBuffer wrap(byte[] a, int off, int len) {
        range(a.length, off, len);
        ByteBuffer b = wrap(a);
        b.limit(off + len);
        b.position(off);
        return b;
    }
    /** JNI NewDirectByteBuffer: memory that native code owns. */
    static ByteBuffer henge_wrap(long address, int n) { return new ByteBuffer(null, address, 0, n, true); }

    static void range(int size, int off, int len) {
        if (off < 0 || len < 0 || len > size - off) throw new IndexOutOfBoundsException("offset " + off + ", length " + len);
    }

    public ByteBuffer slice() { return new ByteBuffer(this, position, remaining()); }
    public ByteBuffer duplicate() { ByteBuffer b = new ByteBuffer(this, 0, capacity); b.limit(limit); b.position(position); return b; }
    public ByteBuffer compact() {
        ByteBuffer rest = duplicate();
        clear();
        put(rest);
        return this;
    }
    public ByteBuffer order(ByteOrder o) { big = o == ByteOrder.BIG_ENDIAN; return this; }
    public ByteOrder order() { return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN; }
    public boolean hasArray() { return hb != null; }
    public byte[] array() { if (hb == null) throw new UnsupportedOperationException(); return (byte[]) hb; }

    public byte get() { return (byte) load(take(1), 1); }
    public byte get(int i) { return (byte) load(at(i, 1), 1); }
    public ByteBuffer put(byte b) { store(room(1), 1, b); return this; }
    public ByteBuffer put(int i, byte b) { store(at(i, 1), 1, b); return this; }
    public ByteBuffer get(byte[] dst) { return get(dst, 0, dst.length); }
    public ByteBuffer get(byte[] dst, int off, int len) { range(dst.length, off, len); read(take(len), dst, off, len); return this; }
    public ByteBuffer put(byte[] src) { return put(src, 0, src.length); }
    public ByteBuffer put(byte[] src, int off, int len) { range(src.length, off, len); write(room(len), src, off, len); return this; }
    public ByteBuffer put(ByteBuffer src) { super.put(src); return this; }

    public char getChar() { return (char) load(take(2), 2); }
    public char getChar(int i) { return (char) load(at(i, 2), 2); }
    public ByteBuffer putChar(char v) { store(room(2), 2, v); return this; }
    public ByteBuffer putChar(int i, char v) { store(at(i, 2), 2, v); return this; }
    public CharBuffer asCharBuffer() { return new CharBuffer(this, position, remaining() >> 1); }

    public short getShort() { return (short) load(take(2), 2); }
    public short getShort(int i) { return (short) load(at(i, 2), 2); }
    public ByteBuffer putShort(short v) { store(room(2), 2, v); return this; }
    public ByteBuffer putShort(int i, short v) { store(at(i, 2), 2, v); return this; }
    public ShortBuffer asShortBuffer() { return new ShortBuffer(this, position, remaining() >> 1); }

    public int getInt() { return (int) load(take(4), 4); }
    public int getInt(int i) { return (int) load(at(i, 4), 4); }
    public ByteBuffer putInt(int v) { store(room(4), 4, v); return this; }
    public ByteBuffer putInt(int i, int v) { store(at(i, 4), 4, v); return this; }
    public IntBuffer asIntBuffer() { return new IntBuffer(this, position, remaining() >> 2); }

    public long getLong() { return load(take(8), 8); }
    public long getLong(int i) { return load(at(i, 8), 8); }
    public ByteBuffer putLong(long v) { store(room(8), 8, v); return this; }
    public ByteBuffer putLong(int i, long v) { store(at(i, 8), 8, v); return this; }
    public LongBuffer asLongBuffer() { return new LongBuffer(this, position, remaining() >> 3); }

    public float getFloat() { return Float.intBitsToFloat((int) load(take(4), 4)); }
    public float getFloat(int i) { return Float.intBitsToFloat((int) load(at(i, 4), 4)); }
    public ByteBuffer putFloat(float v) { store(room(4), 4, Float.floatToRawIntBits(v)); return this; }
    public ByteBuffer putFloat(int i, float v) { store(at(i, 4), 4, Float.floatToRawIntBits(v)); return this; }
    public FloatBuffer asFloatBuffer() { return new FloatBuffer(this, position, remaining() >> 2); }

    public double getDouble() { return Double.longBitsToDouble(load(take(8), 8)); }
    public double getDouble(int i) { return Double.longBitsToDouble(load(at(i, 8), 8)); }
    public ByteBuffer putDouble(double v) { store(room(8), 8, Double.doubleToRawLongBits(v)); return this; }
    public ByteBuffer putDouble(int i, double v) { store(at(i, 8), 8, Double.doubleToRawLongBits(v)); return this; }
    public DoubleBuffer asDoubleBuffer() { return new DoubleBuffer(this, position, remaining() >> 3); }

    public int compareTo(ByteBuffer o) {
        int n = Math.min(remaining(), o.remaining());
        for (int i = 0; i < n; i++) {
            int d = get(position + i) - o.get(o.position + i);
            if (d != 0) return d;
        }
        return remaining() - o.remaining();
    }
    public boolean equals(Object o) { return o instanceof ByteBuffer && compareTo((ByteBuffer) o) == 0; }
    public int hashCode() { int h = 1; for (int i = limit - 1; i >= position; i--) h = 31 * h + get(i); return h; }
}
