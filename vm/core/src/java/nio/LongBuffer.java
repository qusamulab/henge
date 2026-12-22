package java.nio;

public class LongBuffer extends Buffer {
    private LongBuffer(long[] a, int off, int len) { super(a, 0, 0, 3, a.length, false); limit(off + len); position(off); }
    LongBuffer(Buffer b, int from, int cap) { super(b, from, 3, cap); }

    public static LongBuffer allocate(int n) { return new LongBuffer(new long[n], 0, n); }
    public static LongBuffer wrap(long[] a) { return new LongBuffer(a, 0, a.length); }
    public static LongBuffer wrap(long[] a, int off, int len) { return new LongBuffer(a, off, len); }

    public LongBuffer slice() { return new LongBuffer(this, position << 3, remaining()); }
    public LongBuffer duplicate() { LongBuffer b = new LongBuffer(this, 0, capacity); b.limit(limit); b.position(position); return b; }
    public ByteOrder order() { return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN; }
    public boolean hasArray() { return hb instanceof long[]; }
    public long[] array() { if (!hasArray()) throw new UnsupportedOperationException(); return (long[]) hb; }

    public long get() { return load(take(1), 8); }
    public long get(int i) { return load(at(i, 1), 8); }
    public LongBuffer put(long v) { store(room(1), 8, v); return this; }
    public LongBuffer put(int i, long v) { store(at(i, 1), 8, v); return this; }
    public LongBuffer get(long[] a) { return get(a, 0, a.length); }
    public LongBuffer get(long[] a, int off, int len) { ByteBuffer.range(a.length, off, len); read(take(len), a, off, len); return this; }
    public LongBuffer put(long[] a) { return put(a, 0, a.length); }
    public LongBuffer put(long[] a, int off, int len) { ByteBuffer.range(a.length, off, len); write(room(len), a, off, len); return this; }
    public LongBuffer put(LongBuffer src) { super.put(src); return this; }
}
